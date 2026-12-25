#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Data/TileData.h"
#include "Engine/Data/TileEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/BSPModel.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static bool isLiquidTile(Pointi gridPos, mm8::TerrainLiquid liquid, bool burning) {
    // A tile of this liquid that does or doesn't carry the tile table's burning mark.
    const TileData &tile = pOutdoor->pTerrain.tileDataByGrid(gridPos);
    return (tile.flags & TILE_WATER) && mm8::terrainLiquid(pOutdoor->mm8TileTable, tile.sourceTileset) == liquid &&
        static_cast<bool>(tile.flags & TILE_BURN) == burning;
}

static bool insideBorder(Pointi gridPos) {
    // Outdoors the party is held inside this square, so a tile past it can't be walked on.
    const Vec2i corner = gridToWorld(gridPos);
    return -maxPartyAxisDistance <= corner.x && corner.x + 512 <= maxPartyAxisDistance &&
        -maxPartyAxisDistance <= corner.y - 512 && corner.y <= maxPartyAxisDistance;
}

static Vec3f tileCenter(Pointi gridPos) {
    const Vec2i corner = gridToWorld(gridPos);
    const Vec3f center(corner.x + 256, corner.y - 256, 0);
    return Vec3f(center.x, center.y, pOutdoor->pTerrain.heightByPos(center));
}

static bool clearOfModels(const Vec3f &pos, int margin) {
    return std::ranges::none_of(pOutdoor->pBModels, [&](const BSPModel &model) {
        const BBoxi &box = model.boundingBox;
        return box.x1 - margin <= pos.x && pos.x <= box.x2 + margin && box.y1 - margin <= pos.y && pos.y <= box.y2 + margin;
    });
}

static bool clearOfDecorations(const Vec3f &pos, float margin) {
    return std::ranges::none_of(pLevelDecorations, [&](const LevelDecoration &decoration) {
        return std::abs(decoration.vPosition.x - pos.x) <= margin && std::abs(decoration.vPosition.y - pos.y) <= margin;
    });
}

static Vec3f liquidPatch(mm8::TerrainLiquid liquid, bool burning) {
    // The middle of a three by three patch of the liquid, inside the border and away from buildings.
    for (int y = 10; y < 117; ++y) {
        for (int x = 10; x < 117; ++x) {
            bool patch = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    patch = patch && insideBorder(Pointi(x + dx, y + dy)) && isLiquidTile(Pointi(x + dx, y + dy), liquid, burning);
            if (patch && clearOfModels(tileCenter(Pointi(x, y)), 512))
                return tileCenter(Pointi(x, y));
        }
    }
    throw Exception("No patch of liquid {} on {}", std::to_underlying(liquid), pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static Vec3f flatShoreFacingEast(mm8::TerrainLiquid liquid, bool burning) {
    // The middle of a dry tile with three tiles of the liquid east of it, on three rows of flat ground inside the
    // border with nothing in the way.
    for (int y = 10; y < 117; ++y) {
        for (int x = 10; x < 114; ++x) {
            bool shore = true;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 3; ++dx)
                    shore = shore && insideBorder(Pointi(x + dx, y + dy));
                for (int dx = -1; dx <= 0; ++dx)
                    shore = shore && !pOutdoor->pTerrain.isWaterByGrid(Pointi(x + dx, y + dy));
                for (int dx = 1; dx <= 3; ++dx)
                    shore = shore && isLiquidTile(Pointi(x + dx, y + dy), liquid, burning);
            }
            const int height = pOutdoor->pTerrain.vertexByGridUnsafe(Pointi(x, y)).z;
            for (int vy = y - 1; vy <= y + 2; ++vy)
                for (int vx = x - 1; vx <= x + 4; ++vx)
                    shore = shore && pOutdoor->pTerrain.vertexByGridUnsafe(Pointi(vx, vy)).z == height;
            for (int dx = 0; dx <= 3; ++dx)
                shore = shore && clearOfDecorations(tileCenter(Pointi(x + dx, y)), 512);
            if (shore && clearOfModels(tileCenter(Pointi(x, y)), 2048))
                return tileCenter(Pointi(x, y));
        }
    }
    throw Exception("No flat shore of liquid {} on {}", std::to_underlying(liquid), pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static void arriveAtMapCenter(EngineController &game, std::string_view map) {
    // The middle of every map these tests visit is dry ground.
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 0), 0);
    landOnArrivalFloor(game);
}

static void walkEast(EngineController &game, const Vec3f &shore) {
    // The party walks east for up to six seconds, and stops once it is three tiles out.
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 60 && worldToGrid(pParty->pos).x < worldToGrid(shore).x + 3; ++frame)
        game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
}

GAME_TEST(MM8Hazards, LavaBurnsOnlyAPartyStandingInIt) {
    // Lava burned a party that was in the air above it.
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("d38.blv"), Vec3f(2304, -9664, 1), 0); // The middle of a lava pool.
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer <= pParty->GetPlayingTime(); ++frame)
        game.tick(); // The lava burns the party for the first time.
    ASSERT_GE(pParty->floor_face_id, 0);
    ASSERT_TRUE(pIndoor->faces[pParty->floor_face_id].attributes & FACE_IsLava);
    ASSERT_GT(pParty->_6FC_water_lava_timer, pParty->GetPlayingTime());
    const float ground = pParty->pos.z;
    for (bool jump : {false, true}) {
        SCOPED_TRACE(jump);
        for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer - pParty->GetPlayingTime() > 52_ticks; ++frame)
            game.tick(); // Stand in the lava until the next burn is a few frames away.
        const Time burnDue = pParty->_6FC_water_lava_timer;
        auto frames = tapes.custom([&] {
            return std::tuple(pParty->pos.z > ground + 1, pParty->GetPlayingTime() > pParty->_6FC_water_lava_timer, pParty->pCharacters[0].health);
        });
        test.startTaping();
        if (jump)
            game.pressAndReleaseKey(PlatformKey::KEY_X);
        for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer == burnDue; ++frame)
            game.tick();
        test.stopTaping();
        ASSERT_NE(pParty->_6FC_water_lava_timer, burnDue);
        const auto airborne = frames.map([](const auto &frame) { return std::get<0>(frame); }).unique();
        EXPECT_EQ(airborne, jump ? tape(true, false) : tape(false)); // The jump key press runs the take-off frame.
        const int health = std::get<2>(frames.front());
        EXPECT_EQ(frames.contains(std::tuple(true, true, health)), jump); // The burn came due while the party was in the air.
        EXPECT_FALSE(frames.contains([&](const auto &frame) { return std::get<0>(frame) && std::get<2>(frame) != health; }));
        EXPECT_FALSE(std::get<0>(frames.back()));
        EXPECT_LT(std::get<2>(frames.back()), health);
    }
}

GAME_TEST(MM8Hazards, ShoreStopsAWalkIntoTheSeaThatWaterWalkCarries) {
    // A party walking into the sea stops at its edge, and walks out over it once Water Walk is cast from the spellbook.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100; // Water Walk carries the party only while its caster has mana left.
    arriveAtMapCenter(game, "out01.odm");
    const Vec3f shore = flatShoreFacingEast(mm8::TERRAIN_LIQUID_WATER, false);
    int walkIndex = -1; // 0 walks without Water Walk, 1 with it.
    auto frames = tapes.custom([&] {
        return std::tuple(walkIndex, pParty->WaterWalkActive(), static_cast<int>(pParty->pos.x - shore.x),
                          pOutdoor->pTerrain.isWaterByPos(pParty->pos), static_cast<bool>(pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER),
                          static_cast<bool>(pParty->uFlags & PARTY_FLAG_WATER_DAMAGE));
    });
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();

    for (int index : {0, 1}) {
        walkIndex = index;
        game.teleportTo(engine->_currentLoadedMapId, shore, 0);
        ASSERT_FALSE(pOutdoor->pTerrain.isWaterByPos(pParty->pos));
        ASSERT_FALSE(pParty->isAirborne());
        if (index == 1) {
            game.castSpell(0, SPELL_WATER_WATER_WALK);
            game.tick(); // The cast lands.
            ASSERT_TRUE(pParty->WaterWalkActive());
        }
        walkEast(game, shore);
    }

    for (int index : {0, 1}) {
        SCOPED_TRACE(index);
        const bool waterWalk = index == 1;
        const auto walk = frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
        const auto east = walk.map([](const auto &frame) { return std::get<2>(frame); });
        EXPECT_EQ(walk.map([](const auto &frame) { return std::get<1>(frame); }).unique().back(), waterWalk);
        EXPECT_GT(east.max(), 128); // The party walks up to the water.
        if (waterWalk) {
            EXPECT_GE(east.max(), 2 * 512 + 256); // Into the third tile of the sea.
            EXPECT_TRUE(std::get<3>(walk.back()));
            EXPECT_TRUE(std::get<4>(walk.back()));
            EXPECT_FALSE(walk.contains([](const auto &frame) { return std::get<3>(frame) && !std::get<4>(frame); }));
        } else {
            EXPECT_LT(east.max(), 256); // The sea starts a half tile east of the shore tile's middle.
            EXPECT_FALSE(walk.contains([](const auto &frame) { return std::get<3>(frame) || std::get<4>(frame); }));
        }
        EXPECT_FALSE(walk.contains([](const auto &frame) { return std::get<5>(frame); }));
    }
    EXPECT_EQ(health.size(), 1);
}

GAME_TEST(MM8Hazards, IronsandLavaBurnsAndOtherLiquidsDrown) {
    // A party in Ironsand Desert's lava was drowning in it. The tile table marks that lava as burning, and it burns
    // for a tenth of a member's health. The Plane of Fire's lava, Shadowspire's tar and the sea drown for as much.
    struct Case {
        std::string_view map;
        mm8::TerrainLiquid liquid;
        bool burning;
    };
    const std::array cases = {Case{"out01.odm", mm8::TERRAIN_LIQUID_WATER, false}, Case{"out04.odm", mm8::TERRAIN_LIQUID_LAVA, true},
                              Case{"elemf.odm", mm8::TERRAIN_LIQUID_LAVA, false}, Case{"out06.odm", mm8::TERRAIN_LIQUID_TAR, false}};
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none()); // Regeneration would heal between the hits.
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0); // A resistance roll would halve some hits.
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_WATER), 0);
    const int tenth = hero.GetMaxHealth() / 10;
    ASSERT_GT(tenth, 0);
    int liquidIndex = -1; // The case whose liquid the party is in.
    auto frames = tapes.custom([&] {
        return std::tuple(liquidIndex, static_cast<bool>(pParty->uFlags & PARTY_FLAG_BURNING),
                          static_cast<bool>(pParty->uFlags & PARTY_FLAG_WATER_DAMAGE), hero.health, engine->_statusBar->get());
    });
    const auto inCase = [&](int index) {
        return frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
    };
    const auto health = [](const auto &frame) { return std::get<3>(frame); };
    test.startTaping();
    game.tick();

    for (int index = 0; index < std::ssize(cases); ++index) {
        SCOPED_TRACE(cases[index].map);
        liquidIndex = -1;
        engine->config->debug.NoDamage.setValue(true); // The middle of the Plane of Fire is a cliff top.
        arriveAtMapCenter(game, cases[index].map);
        engine->config->debug.NoDamage.setValue(false);
        Vec3f liquid = liquidPatch(cases[index].liquid, cases[index].burning);
        if (engine->config->gameplay.FixMM8OutdoorLiquidFloor.value())
            liquid.z -= 60; // This fixture starts standing in the liquid rather than falling to its native floor.
        liquidIndex = index;
        game.teleportTo(engine->_currentLoadedMapId, liquid, 0);
        for (int frame = 0; frame < 40 && inCase(index).map(health).unique().size() < 3; ++frame)
            game.tick(); // The liquid hurts the party twice.
    }

    for (int index = 0; index < std::ssize(cases); ++index) {
        SCOPED_TRACE(cases[index].map);
        const bool burning = cases[index].burning;
        const auto frames = inCase(index);
        EXPECT_EQ(frames.map([](const auto &frame) { return std::pair(std::get<1>(frame), std::get<2>(frame)); }).unique(),
                  tape(std::pair(burning, !burning)));
        EXPECT_EQ(frames.map(health).unique().adjacentDeltas(), tape(-tenth, -tenth));
        EXPECT_TRUE(frames.contains([&](const auto &frame) {
            return std::get<4>(frame) == (burning ? "You are burning!" : "You are drowning!");
        }));
    }
}

GAME_TEST(MM8Hazards, WaterAndLavaKeepTheirCadencePastTheLowWord) {
    // Past 2^31 ticks of playing time the stored water or lava deadline read as long gone, and the party took damage on
    // every frame. Each liquid crosses both a sign flip and a wrap to zero of the deadline's low word.
    struct Case {
        std::string_view map;
        mm8::TerrainLiquid liquid;
        bool burning;
        int interval;
        int64_t boundary;
    };
    const std::array cases = {Case{"out01.odm", mm8::TERRAIN_LIQUID_WATER, false, 64, int64_t(1) << 31},
                              Case{"out04.odm", mm8::TERRAIN_LIQUID_LAVA, true, 128, int64_t(1) << 32},
                              Case{"out04.odm", mm8::TERRAIN_LIQUID_LAVA, true, 128, int64_t(3) << 31},
                              Case{"out01.odm", mm8::TERRAIN_LIQUID_WATER, false, 64, int64_t(1) << 33}};
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none()); // Regeneration would heal between the hits.
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0); // A resistance roll would halve some hits.
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_WATER), 0);
    const int fullHealth = hero.GetMaxHealth();
    int caseIndex = -1;
    auto frames = tapes.custom([&] {
        const uint32_t deadline = static_cast<uint32_t>(pParty->_6FC_water_lava_timer.ticks());
        const int32_t ahead = std::bit_cast<int32_t>(deadline - static_cast<uint32_t>(pParty->GetPlayingTime().ticks())); // Native keeps only the low word.
        return std::tuple(caseIndex, pParty->GetPlayingTime().ticks(), hero.health, ahead);
    });
    test.startTaping();
    game.tick();

    for (int index = 0; index < std::ssize(cases); ++index) {
        caseIndex = -1;
        if (index == 0 || cases[index].map != cases[index - 1].map) {
            arriveAtMapCenter(game, cases[index].map);
            Vec3f liquid = liquidPatch(cases[index].liquid, cases[index].burning);
            if (engine->config->gameplay.FixMM8OutdoorLiquidFloor.value())
                liquid.z -= 60; // This fixture starts standing in the liquid rather than falling to its native floor.
            game.teleportTo(engine->_currentLoadedMapId, liquid, 0);
            for (int frame = 0; frame < 10 && !(pParty->uFlags & (PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE)); ++frame)
                game.tick();
            ASSERT_TRUE(static_cast<bool>(pParty->uFlags & (cases[index].burning ? PARTY_FLAG_BURNING : PARTY_FLAG_WATER_DAMAGE)));
        }
        hero.health = fullHealth;
        pParty->GetPlayingTime() = Time::fromTicks(cases[index].boundary - 64); // Declared fixture: the party has played this long.
        caseIndex = index;
        game.tick(30); // Three lava burns, the low word turns over after five frames.
    }

    for (int index = 0; index < std::ssize(cases); ++index) {
        SCOPED_TRACE(index);
        const int interval = cases[index].interval;
        const auto run = frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
        ASSERT_EQ(run.size(), 30);
        EXPECT_GT(std::get<1>(run.back()), cases[index].boundary);
        // The first frame is due, as the old deadline is stale, and then each frame past the deadline the last hit set.
        std::vector<int64_t> hits;
        std::vector<int64_t> due;
        int health = fullHealth;
        int64_t next = std::numeric_limits<int64_t>::min();
        for (const auto &frame : run) {
            const int64_t now = std::get<1>(frame);
            if (std::get<2>(frame) < health) {
                hits.push_back(now);
                EXPECT_EQ(std::get<3>(frame), interval);
            }
            if (now > next) {
                due.push_back(now);
                next = now + interval;
            }
            health = std::get<2>(frame);
        }
        EXPECT_EQ(hits, due);
        EXPECT_GE(hits.size(), 3);
    }
}

GAME_TEST(MM8Hazards, WaterWalkStopsAtTheEdgeOfIronsandLava) {
    // Water Walk carried the party out over Ironsand Desert's lava. It carries the party over every liquid but one the
    // tile table marks as burning.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100; // Water Walk carries the party only while its caster has mana left.
    arriveAtMapCenter(game, "out04.odm");
    const Vec3f shore = flatShoreFacingEast(mm8::TERRAIN_LIQUID_LAVA, true);
    game.teleportTo(engine->_currentLoadedMapId, shore, 0);
    auto frames = tapes.custom([shore] {
        return std::tuple(pParty->WaterWalkActive(), static_cast<int>(pParty->pos.x - shore.x),
                          static_cast<bool>(pParty->uFlags & (PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE)));
    });
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();

    game.castSpell(0, SPELL_WATER_WATER_WALK);
    walkEast(game, shore);

    const auto east = frames.map([](const auto &frame) { return std::get<1>(frame); });
    EXPECT_EQ(frames.map([](const auto &frame) { return std::get<0>(frame); }).unique(), tape(false, true));
    EXPECT_GT(east.max(), 128); // The party walks up to the lava.
    EXPECT_LT(east.max(), 256); // The lava starts a half tile east of the shore tile's middle.
    EXPECT_FALSE(frames.contains([](const auto &frame) { return std::get<2>(frame); }));
    EXPECT_EQ(health.size(), 1);
}

GAME_TEST(MM8Hazards, LevitationCarriesThePartyOverTheSeaAndIronsandLava) {
    // A levitating party stopped at the edge of the sea and of Ironsand Desert's lava. Levitate carries the party over
    // both, and neither hurts it.
    struct Case {
        std::string_view map;
        mm8::TerrainLiquid liquid;
        bool burning;
    };
    const std::array cases = {Case{"out01.odm", mm8::TERRAIN_LIQUID_WATER, false}, Case{"out04.odm", mm8::TERRAIN_LIQUID_LAVA, true}};
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    int walkIndex = -1; // The case whose shore the party walks from.
    Vec3f shore;
    auto frames = tapes.custom([&] {
        return std::tuple(walkIndex, mm8::partyLevitates(), static_cast<int>(pParty->pos.x - shore.x),
                          static_cast<bool>(pParty->uFlags & (PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE)));
    });
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();

    game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
    game.tick(); // The cast lands.
    ASSERT_TRUE(mm8::partyLevitates());
    for (int index = 0; index < std::ssize(cases); ++index) {
        SCOPED_TRACE(cases[index].map);
        walkIndex = -1;
        arriveAtMapCenter(game, cases[index].map);
        shore = flatShoreFacingEast(cases[index].liquid, cases[index].burning);
        game.teleportTo(engine->_currentLoadedMapId, shore, 0);
        walkIndex = index;
        walkEast(game, shore);
    }

    for (int index = 0; index < std::ssize(cases); ++index) {
        SCOPED_TRACE(cases[index].map);
        const auto walk = frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
        EXPECT_EQ(walk.map([](const auto &frame) { return std::get<1>(frame); }).unique(), tape(true));
        const auto east = walk.map([](const auto &frame) { return std::get<2>(frame); });
        EXPECT_GE(east.max(), 2 * 512 + 256); // Into the third liquid tile.
    }
    EXPECT_FALSE(frames.contains([](const auto &frame) { return std::get<3>(frame); }));
    EXPECT_EQ(health.size(), 1);
}

GAME_TEST(MM8Hazards, OnlyAPartyMembersLevitationCarriesThePartyOverTheSea) {
    // Levitate on a roster member outside the party doesn't carry the party over the sea. Once a party member
    // levitates, the party walks out over it.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    ASSERT_GT(pParty->pCharacters.rosterSize(), 6);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(6));
    const Time expiry = pParty->GetPlayingTime() + Duration::fromDays(20);
    ASSERT_TRUE(mm8::applyPersonalBuff(&pParty->pCharacters.rosterAt(6).mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE],
        expiry, MASTERY_EXPERT, 2)); // Declared instead of cast.
    arriveAtMapCenter(game, "out01.odm");
    const Vec3f shore = flatShoreFacingEast(mm8::TERRAIN_LIQUID_WATER, false);
    int walkIndex = -1; // 0 walks with only the roster member levitating, 1 with the hero levitating too.
    auto frames = tapes.custom([&] {
        return std::tuple(walkIndex, mm8::partyLevitates(), static_cast<int>(pParty->pos.x - shore.x));
    });
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();

    for (int index : {0, 1}) {
        walkIndex = -1;
        game.teleportTo(engine->_currentLoadedMapId, shore, 0);
        if (index == 1)
            ASSERT_TRUE(mm8::applyPersonalBuff(&pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE],
                expiry, MASTERY_EXPERT, 2)); // Declared instead of cast.
        walkIndex = index;
        walkEast(game, shore);
    }

    for (int index : {0, 1}) {
        SCOPED_TRACE(index);
        const auto walk = frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
        const auto east = walk.map([](const auto &frame) { return std::get<2>(frame); });
        EXPECT_EQ(walk.map([](const auto &frame) { return std::get<1>(frame); }).unique(), tape(index == 1));
        EXPECT_GT(east.max(), 128); // The party walks up to the water.
        if (index == 1) {
            EXPECT_GE(east.max(), 2 * 512 + 256); // Into the third tile of the sea.
        } else {
            EXPECT_LT(east.max(), 256); // The sea starts a half tile east of the shore tile's middle.
        }
    }
    EXPECT_EQ(health.size(), 1);
}

GAME_TEST(MM8Hazards, FlyLiftsThePartyAndSetsItDownWhenTheSpellRunsOut) {
    // Fly cast from the spellbook lets the fly up key lift the party, and the party comes back down when the spell runs
    // out.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_AIR, CombinedSkillValue(1, MASTERY_GRANDMASTER)); // Grandmaster Fly drains no mana.
    hero.setSpellKnown(SPELL_AIR_FLY);
    hero.mana = 100; // The fly up key lifts the party only while Fly's caster has mana left.
    arriveAtMapCenter(game, "out01.odm");
    auto frames = tapes.custom([] {
        return std::tuple(pParty->FlyActive(), static_cast<bool>(pParty->bFlying), static_cast<int>(pParty->pos.z - arrivalFloor().z));
    });
    auto time = tapes.time();
    test.startTaping();
    game.tick();

    game.castSpell(0, SPELL_AIR_FLY);
    game.tick(); // The cast lands.
    ASSERT_TRUE(pParty->FlyActive());
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(10); // The party rises for a second.
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    for (int frame = 0; frame < 1300 && pParty->FlyActive(); ++frame)
        game.tick(); // The party hovers for the hour that one skill point buys.
    for (int frame = 0; frame < 100 && (pParty->isAirborne() || pParty->pos.z > arrivalFloor().z + 1); ++frame)
        game.tick(); // The party falls.

    const auto height = frames.map([](const auto &frame) { return std::get<2>(frame); });
    EXPECT_EQ(frames.map([](const auto &frame) { return std::get<0>(frame); }).unique(), tape(false, true, false));
    EXPECT_EQ(frames.map([](const auto &frame) { return std::get<1>(frame); }).unique(), tape(false, true, false));
    EXPECT_GT(height.max(), 100);
    const auto spellRanOutInTheAir = [](const auto &frame) { return !std::get<0>(frame) && std::get<2>(frame) > 100; };
    EXPECT_TRUE(frames.contains(spellRanOutInTheAir));
    EXPECT_EQ(frames.back(), std::tuple(false, false, 1)); // Outdoors the party stands a unit above the ground.
    EXPECT_GE(time.back() - time.front(), Duration::fromHours(1));
}

GAME_TEST(MM8Hazards, DISABLED_CaptureIronsandLavaBurns) {
    // Frames for review: the party in Ironsand Desert's lava before and after its first burn, and Water Walk stopped at
    // the lava's edge.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100;
    arriveAtMapCenter(game, "out04.odm");
    game.teleportTo(engine->_currentLoadedMapId, liquidPatch(mm8::TERRAIN_LIQUID_LAVA, true), 0);
    game.tick();
    capture("arrived");
    const int health = hero.health;
    for (int frame = 0; frame < 40 && hero.health == health; ++frame)
        game.tick(); // The lava burns the party.
    ASSERT_LT(hero.health, health);
    capture("burning");
    const Vec3f shore = flatShoreFacingEast(mm8::TERRAIN_LIQUID_LAVA, true);
    game.teleportTo(engine->_currentLoadedMapId, shore, 0);
    game.castSpell(0, SPELL_WATER_WATER_WALK);
    walkEast(game, shore);
    ASSERT_TRUE(pParty->WaterWalkActive());
    capture("waterwalk-edge");
}
