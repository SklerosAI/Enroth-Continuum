#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8GFPresentationTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Application/GameConfig.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Seasons.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace gt = gf_mm8_test;

static bool drawnOpaqueAt(const RenderBillboardD3D &billboard, int x, int y) {
    // Whether an opaque texel of the billboard covers the pixel, mapped as Vis::IsPointInsideD3DBillboard maps it.
    const float left = billboard.pQuads[0].pos.x, right = billboard.pQuads[3].pos.x;
    const float top = billboard.pQuads[0].pos.y, bottom = billboard.pQuads[1].pos.y;
    if (x < std::min(left, right) || x > std::max(left, right) || y < std::min(top, bottom) || y > std::max(top, bottom))
        return false;
    const auto &rgba = billboard.texture->rgba();
    const int sx = static_cast<int>(rgba.width() * (x - left) / (right - left));
    const int sy = static_cast<int>(rgba.height() * (y - top) / (bottom - top));
    return sx >= 0 && sx < rgba.width() && sy >= 0 && sy < rgba.height() && rgba[sy][sx] != Color();
}

static Pointi lowFrontPixel(int decoration) {
    // A pixel 6 to 10 pixels above the bottom of the decoration's billboard where the decoration is opaque and no
    // other billboard at its depth or nearer is drawn over it.
    std::vector<const RenderBillboardD3D *> drawn;
    for (unsigned i = 0; i < render->uNumBillboardsToDraw; ++i)
        if (render->pSortedBillboardRenderListD3D[i] && render->pSortedBillboardRenderListD3D[i]->sParentBillboardID >= 0)
            drawn.push_back(render->pSortedBillboardRenderListD3D[i]);
    const auto own = std::ranges::find_if(drawn, [decoration](const RenderBillboardD3D *billboard) {
        return pBillboardRenderList[billboard->sParentBillboardID].object_pid == Pid::decoration(decoration);
    });
    if (own == drawn.end())
        throw Exception("Decoration {} isn't drawn", decoration);
    const RenderBillboardD3D &target = **own;
    const int depth = pBillboardRenderList[target.sParentBillboardID].view_space_z;
    const int bottom = static_cast<int>(target.pQuads[1].pos.y);
    const int left = static_cast<int>(std::min(target.pQuads[0].pos.x, target.pQuads[3].pos.x)) + 1;
    const int right = static_cast<int>(std::max(target.pQuads[0].pos.x, target.pQuads[3].pos.x));
    for (int y = bottom - 6; y >= bottom - 10; --y) {
        for (int x = left; x < right; ++x) {
            if (!drawnOpaqueAt(target, x, y))
                continue;
            const bool covered = std::ranges::any_of(drawn, [&](const RenderBillboardD3D *other) {
                return other != &target && pBillboardRenderList[other->sParentBillboardID].view_space_z <= depth &&
                       drawnOpaqueAt(*other, x, y);
            });
            if (!covered)
                return Pointi(x, y);
        }
    }
    throw Exception("Decoration {} has no uncovered opaque pixel near its bottom", decoration);
}

static int decorationSprite(const LevelDecoration &decoration) {
    // The first sprite frame of the decoration's animation, as the outdoor decoration pass picks it.
    const int sprite = pDecorationTable->decoration(decoration.uDecorationDescID)->uSpriteID;
    return engine->config->graphics.SeasonsChange.value() ? spriteIdForSeason(sprite, pParty->uCurrentMonth) : sprite;
}

static std::vector<Duration> spriteFrameStarts(int sprite) {
    // When each frame of a sprite animation starts, followed by the animation's length.
    std::vector<Duration> result = {Duration()};
    for (int frame = sprite;; ++frame) {
        const SpriteFrame &data = pSpriteFrameTable->pSpriteSFrames[frame];
        result.push_back(result.back() + data.frameLength);
        if (!(data.flags & SPRITE_FRAME_HAS_MORE))
            return result;
    }
}

static int boundarySamples(const auto &samples, const std::vector<Duration> &starts) {
    // Samples within 8 ticks past a frame start. Native animations ran on a 16 Hz clock, which still showed the
    // previous frame there.
    int result = 0;
    for (const auto &[phase, frame] : samples)
        result += frame > 0 && frame + 1 < std::ssize(starts) && phase < (starts[frame] + Duration::fromTicks(8)).ticks();
    return result;
}

static void expectFrameWindows(const auto &samples, const std::vector<Duration> &starts) {
    // Every sample shows the frame whose half-open window holds its animation phase.
    for (const auto &[phase, frame] : samples) {
        SCOPED_TRACE(phase);
        ASSERT_GE(frame, 0);
        ASSERT_LT(frame + 1, std::ssize(starts));
        EXPECT_GE(phase, starts[frame].ticks());
        EXPECT_LT(phase, starts[frame + 1].ticks());
    }
}

GAME_TEST(MM8GFPresentation, CompositeEnchantmentsReachActualMeleeDamageWithoutLosingTheirOtherBonuses) {
    const bool old = engine->config->gameplay.FixMM8CompositeEnchantmentDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8CompositeEnchantmentDamage.setValue(old));
    struct Case { ItemEnchantment enchantment; bool fixed; int state; bool immune; };
    const std::array cases = {
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 0, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 0, false},
        Case{ITEM_ENCHANTMENT_ASSASINS, false, 0, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, false, 0, false},
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 0, true}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 0, true},
        Case{ITEM_ENCHANTMENT_ASSASINS, true, 1, false}, Case{ITEM_ENCHANTMENT_BARBARIANS, true, 2, false}};
    for (const auto &sample : cases) {
        SCOPED_TRACE(fmt::format("enchantment{} fixed{} state{} immune{}", std::to_underlying(sample.enchantment),
            sample.fixed, sample.state, sample.immune));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(gt::create(game, CLASS_MM8_DARK_ELF));
        engine->config->gameplay.FixMM8CompositeEnchantmentDamage.setValue(sample.fixed);
        auto &hero = pParty->pCharacters[0];
        ASSERT_GE(hero.maxSkillMastery(SKILL_SWORD), MASTERY_NOVICE);
        ASSERT_GE(hero.maxSkillMastery(SKILL_TRAP_DISARM), MASTERY_NOVICE);
        hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
        hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue::novice());
        hero._stats[ATTRIBUTE_ACCURACY] = 30000; // Declared accurate combat fixture, not stat progression.
        hero.sACModifier = 10; // Declared positive AC fixture keeps the native zero clamp outside this bonus comparison.
        const int disarm = hero.getActualSkillValue(SKILL_TRAP_DISARM).level();
        const int armor = hero.GetActualAC();
        const int itemArmor = hero.GetItemsBonus(ATTRIBUTE_AC_BONUS);
        ASSERT_GT(armor, 0);
        const int owner = gt::weapon(sample.enchantment);
        if (sample.state != 2)
            ASSERT_NO_FATAL_FAILURE(gt::equip(game, owner));
        if (sample.state == 1)
            hero.inventory.entry(owner)->flags |= ITEM_BROKEN; // Declared broken source; breaking acquisition belongs elsewhere.
        const bool functional = sample.state == 0;
        EXPECT_EQ(hero.getActualSkillValue(SKILL_TRAP_DISARM).level(),
            disarm + (functional && sample.enchantment == ITEM_ENCHANTMENT_ASSASINS ? 2 : 0));
        const int armorDelta = functional && sample.enchantment == ITEM_ENCHANTMENT_BARBARIANS ? 5 : 0;
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_AC_BONUS), itemArmor + armorDelta);
        EXPECT_EQ(hero.GetActualAC(), armor + armorDelta);
        const auto weapon = ore_test::nativeItem(*hero.inventory.entry(owner));
        const int actor = gt::dummy(game, 150);
        pActors[actor].monsterInfo.resPhysical = 200; // Native 65000 immunity isolates the added damage packet.
        pActors[actor].monsterInfo.resBody = sample.immune ? 200 : 0;
        pActors[actor].monsterInfo.resWater = sample.immune ? 200 : 0;
        const bool addsDamage = sample.fixed && functional && !sample.immune;
        bool hit = false;
        for (int attempt = 0; attempt < (addsDamage ? 12 : 2); ++attempt) {
            ASSERT_NO_FATAL_FAILURE(gt::wait(game));
            game.pointMouseAtActor(actor);
            const int before = pActors[actor].hp;
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            EXPECT_GT(hero.timeToRecovery, 0_ticks);
            const int damage = before - pActors[actor].hp;
            if (!addsDamage) {
                EXPECT_EQ(damage, 0);
            } else if (damage) {
                hit = true;
                if (sample.enchantment == ITEM_ENCHANTMENT_ASSASINS) {
                    EXPECT_EQ(damage, 5);
                } else {
                    EXPECT_GE(damage, 6);
                    EXPECT_LE(damage, 8);
                }
                break;
            }
        }
        if (addsDamage)
            EXPECT_TRUE(hit);
        EXPECT_EQ(ore_test::nativeItem(*hero.inventory.entry(owner)), weapon);
    }
}

GAME_TEST(MM8GFPresentation, StatsUseOneNativeConditionWhilePortraitPriorityRemainsIndependent) {
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const bool old = engine->config->gameplay.AlternativeConditionPriorities.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AlternativeConditionPriorities.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (bool alternative : {true, false}) {
        engine->config->gameplay.AlternativeConditionPriorities.setValue(alternative);
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(gt::stats(game));
        EXPECT_EQ(pParty->pCharacters[0].GetMajorConditionIdx(), alternative ? CONDITION_WEAK : CONDITION_DISEASE_SEVERE);
        ASSERT_NO_FATAL_FAILURE(gt::expectStats(text.back()));
        EXPECT_EQ(pParty->pCharacters[0].GetActualMight(), 10);
    }
}

GAME_TEST(MM8GFPresentation, HeldMonsterInfoRevealsOnlyThePermittedResistanceRowsAndHonorsTheExistingPresentationSetting) {
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const bool old = engine->config->settings.ExtendedMonsterInfo.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.ExtendedMonsterInfo.setValue(old));
    const int actor = gt::identificationScene(game);
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (const auto sample : std::array{std::pair{MASTERY_NOVICE, true}, std::pair{MASTERY_GRANDMASTER, true},
                                      std::pair{MASTERY_GRANDMASTER, false}}) {
        ASSERT_NO_FATAL_FAILURE(gt::inspect(game, actor, sample.first, sample.second));
        const bool reveal = sample.first == MASTERY_GRANDMASTER;
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_FIRE,
            !reveal ? localization->str(LSTR_UNKNOWN_VALUE) : sample.second ? "37" : localization->str(LSTR_RESISTANT)));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_WATER,
            reveal ? localization->str(LSTR_NONE) : localization->str(LSTR_UNKNOWN_VALUE)));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_MIND,
            reveal ? localization->str(LSTR_IMMUNE) : localization->str(LSTR_UNKNOWN_VALUE)));
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

GAME_TEST(MM8GFPresentation, AnimatedDecorationShowsEachFrameForItsWholeLength) {
    // An animated decoration shows each frame from its own start up to the next frame's start, so the first frame
    // lasts no longer and the last no shorter than the sprite frame table says.
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    game.goToGame();
    int decoration = -1;
    for (int i = 0; i < std::ssize(pLevelDecorations); ++i) {
        const LevelDecoration &candidate = pLevelDecorations[i];
        const DecorationData *desc = pDecorationTable->decoration(candidate.uDecorationDescID);
        if ((candidate.uFlags & (LEVEL_DECORATION_INVISIBLE | LEVEL_DECORATION_OBELISK_CHEST)) ||
            (desc->uFlags & (DECORATION_DATA_MARKER | DECORATION_DATA_DONT_DRAW | DECORATION_DATA_EMITS_FIRE)))
            continue;
        const int sprite = decorationSprite(candidate);
        const auto starts = spriteFrameStarts(sprite);
        std::set<std::string> names;
        for (int frame = 0; frame + 1 < std::ssize(starts); ++frame)
            names.insert(pSpriteFrameTable->pSpriteSFrames[sprite + frame].textureName);
        if (starts.size() < 3 || std::ssize(names) + 1 != std::ssize(starts) ||
            starts.back() != pSpriteFrameTable->pSpriteSFrames[sprite].animationLength)
            continue;
        if (decoration < 0 || (candidate.vPosition - pParty->pos).length() < (pLevelDecorations[decoration].vPosition - pParty->pos).length())
            decoration = i;
    }
    ASSERT_GE(decoration, 0);
    const LevelDecoration &target = pLevelDecorations[decoration];
    const Vec2f away = (pParty->pos.xy() - target.vPosition.xy()) / (pParty->pos.xy() - target.vPosition.xy()).length();
    const Vec2f stand = target.vPosition.xy() + away * 600.0f;
    const int yaw = std::lround(std::atan2(-away.y, -away.x) * 180 / std::numbers::pi);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(stand.x, stand.y, target.vPosition.z), yaw); // Camera placement fixture.
    game.tick();
    const int sprite = decorationSprite(target);
    const auto spriteStarts = spriteFrameStarts(sprite);
    // Outdoor decorations start their animations |x + y| ticks in.
    const Duration offset = Duration::fromTicks(static_cast<int>(std::abs(target.vPosition.x + target.vPosition.y)));
    auto decorationFrames = tapes.custom([&] {
        int drawn = -1;
        for (int i = 0; i < uNumBillboardsToDraw; ++i) {
            if (pBillboardRenderList[i].object_pid != Pid(OBJECT_Decoration, decoration))
                continue;
            for (int frame = 0; frame + 1 < std::ssize(spriteStarts); ++frame) {
                const auto &images = pSpriteFrameTable->pSpriteSFrames[sprite + frame].sprites;
                if (std::ranges::find(images, pBillboardRenderList[i].sprite) != images.end())
                    drawn = frame;
            }
        }
        return std::pair(((animTimer->time() + offset) % spriteStarts.back()).ticks(), drawn);
    });
    test.startTaping();
    for (int frame = 0; frame < 600 && !boundarySamples(decorationFrames, spriteStarts); ++frame)
        game.tick(); // The animation cycles while the party watches.
    test.stopTaping();
    EXPECT_GT(boundarySamples(decorationFrames, spriteStarts), 0);
    expectFrameWindows(decorationFrames, spriteStarts);
}

GAME_TEST(MM8GFPresentation, DecorationBottomTakesTheMouseOffCenter) {
    // Indoors, the bottom of a sprite away from the middle of the view didn't react to the mouse.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8PickRay.setValue(true));
    constexpr int decoration = 8; // A d07 barrel standing on the floor.
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8PickRay.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(gt::create(game));
        const Vec3f stand(1950, -970, 128); // The barrel stands 350 ahead of this point and 150 to its left.
        game.teleportTo(pMapTable->GetMapInfo("d07.blv"), stand, 180, -20);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        game.tick();
        const int event = decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[decoration].eventVarId]);
        ASSERT_GE(event, 269); // The barrel holds a stat bonus rather than being empty.
        ASSERT_LE(event, 275);
        const std::string name = pNPCTopics[event].pTopic; // What the status bar says while the barrel is pointed at.
        const Pointi point = lowFrontPixel(decoration);
        ASSERT_LT(point.x, pViewport.center().x - 150);
        auto status = tapes.statusBar();
        auto stats = charTapes.custom(0, [](const Character &character) {
            int total = 0;
            for (Attribute stat : allStatAttributes())
                total += character._stats[stat];
            return total;
        });
        test.startTaping();
        game.moveMouse(point);
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick();
        test.stopTaping();
        if (fixed) {
            EXPECT_CONTAINS(status, name);
            EXPECT_MISSES(status, localization->str(LSTR_NOTHING_HERE));
            EXPECT_EQ(stats.delta(), 2);
        } else {
            EXPECT_MISSES(status, name);
            EXPECT_CONTAINS(status, localization->str(LSTR_NOTHING_HERE));
            EXPECT_EQ(stats.delta(), 0);
        }
    }
}

GAME_TEST(MM8GFPresentation, MonsterAtTheSideOfTheIndoorViewCanBePointedAt) {
    // Indoors the view was narrower than GrayFace's, so a monster 36 degrees to the side was out of sight.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8IndoorFov.setValue(true));
    const Vec3f hall(-3200, -2816, 944); // The Abandoned Temple's great hall, level and open for 1400 to the north.
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8IndoorFov.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(gt::create(game));
        const MapId temple = pMapTable->GetMapInfo("d05.blv");
        game.teleportTo(temple, hall, 90);
        game.goToGame();
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        const int monster = game.spawnMonster(hall + Vec3f(0, 600, 0), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
        game.teleportTo(temple, hall, 90 - 36);
        const std::string name = pActors[monster].GetDisplayName();
        auto status = tapes.statusBar();
        test.startTaping();
        if (fixed) {
            game.pointMouseAtActor(monster);
            game.tick();
        } else {
            EXPECT_ANY_THROW(game.pointMouseAtActor(monster));
        }
        test.stopTaping();
        if (fixed)
            EXPECT_CONTAINS(status, name);
        else
            EXPECT_MISSES(status, name);
    }
}

GAME_TEST(MM8GFPresentation, DISABLED_StatsConditionCapture) {
    const char *capture = std::getenv("ENROTH_MM8_GF_STATS_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(gt::create(game)); // World entered through ordinary creation before gameplay HUD rendering.
    const bool old = engine->config->gameplay.AlternativeConditionPriorities.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AlternativeConditionPriorities.setValue(old));
    engine->config->gameplay.AlternativeConditionPriorities.setValue(true);
    auto text = tapes.drawnTexts();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(gt::stats(game));
    ASSERT_NO_FATAL_FAILURE(gt::expectStats(text.back()));
    const auto frame = drawOffscreenGameFrame(game, true);
    EXPECT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(capture, frame);
}

GAME_TEST(MM8GFPresentation, DISABLED_IdentifyMonsterCapture) {
    const char *capture = std::getenv("ENROTH_MM8_GF_IDENTIFY_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(gt::create(game));
    const int actor = gt::identificationScene(game);
    const bool old = engine->config->settings.ExtendedMonsterInfo.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.ExtendedMonsterInfo.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    struct View { Mastery mastery; bool extended; const char *name; };
    for (const auto &view : std::array{View{MASTERY_NOVICE, true, "novice"}, View{MASTERY_GRANDMASTER, true, "gm-numbers"},
                                      View{MASTERY_GRANDMASTER, false, "gm-words"}}) {
        ASSERT_NO_FATAL_FAILURE(gt::inspect(game, actor, view.mastery, view.extended));
        ASSERT_NO_FATAL_FAILURE(gt::expectResistance(text.back(), MAGIC_SCHOOL_FIRE, view.mastery != MASTERY_GRANDMASTER ?
            localization->str(LSTR_UNKNOWN_VALUE) : view.extended ? "37" : localization->str(LSTR_RESISTANT)));
        const auto frame = drawOffscreenGameFrame(game, true);
        EXPECT_EQ(frame.size(), Sizei(640, 480));
        const Path path = Path(capture).parent() / (std::string(Path(capture).stem()) + "-" + view.name + ".png");
        ASSERT_TRUE(isOffscreenCapturePath(path.str().c_str()));
        writeOffscreenCapture(path.str().c_str(), frame);
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}
