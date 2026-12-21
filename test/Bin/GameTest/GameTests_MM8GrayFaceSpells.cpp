#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/MM8SharedSpells2.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIEnums.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIGame.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace {
void createAtPlane(EngineController &game, Class clazz) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, clazz));
    engine->config->debug.AllMagic.setValue(false);
    // Declared empty native-map placement removes first-map cannon and encounter interference.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90);
    engine->config->debug.NoActors.setValue(false);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_TRUE(pActors.empty());
}

void promoteCaster(EngineController &game) {
    game.runGameRoutine([] {
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        auto &hero = pParty->pCharacters[0];
        const auto source = mm8::characterClassIdentity(hero);
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {source.nativeShadow + 1, std::nullopt}}};
        auto plan = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(plan.commit()); // Declared native promotion fixture, not completion of a promotion quest.
    });
}

void settle(EngineController &game) {
    game.goToGame();
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

Vec3f ahead(float distance, float side = 0) {
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    return pParty->pos + forward * distance + Vec3f(-forward.y, forward.x, 0) * side;
}

void placeClock(EngineController &game, Time time) {
    pParty->GetPlayingTime() = time; // Explicit clock-placement fixture; subsequent advance is ordinary input/ticking.
    game.tick(2);
    EXPECT_EQ(pParty->uCurrentHour, time.toCivilTime().hour);
    EXPECT_EQ(pParty->uCurrentMinute, time.toCivilTime().minute);
}

// A declared acquisition-independent RNG fixture: each die takes its maximum face. It never computes spell damage.
class MaximumRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};
} // namespace

GAME_TEST(MM8GrayFaceSpells, ArmageddonRealBookImpactUsesDarkOrNativeMagicAndHitsOnlyOccupiedMembersOnce) {
    const bool initial = engine->config->gameplay.FixMM8ArmageddonDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ArmageddonDamage.setValue(initial));
    ASSERT_NO_FATAL_FAILURE(createAtPlane(game, CLASS_MM8_NECROMANCER));
    ASSERT_NO_FATAL_FAILURE(promoteCaster(game));
    engine->config->debug.NoDamage.setValue(false);
    // Native noncontiguous occupancy, progression, high health and resistance fixtures isolate the two consumers.
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 7});
    GameUI_ReloadPlayerPortraits(1, pParty->pCharacters[1].uCurrentFace);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue(1, MASTERY_MASTER));
    hero.setSpellKnown(SPELL_DARK_ARMAGEDDON);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_DARK), CombinedSkillValue(1, MASTERY_MASTER));
    auto &inactive = pParty->pCharacters.rosterAt(49);
    inactive.health = 777;
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8ArmageddonDamage.setValue(fixed);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(settle(game));
        for (auto &member : pParty->pCharacters) {
            member.inventory.clear();
            member.conditions.resetAll();
            member.pCharacterBuffs.fill(SpellBuff{});
            member.mm8CharacterBuffs.fill(SpellBuff{});
            member._stats[ATTRIBUTE_LUCK] = 13; // Native Luck parameter bonus zero: no probabilistic party reduction.
            member._statBonuses[ATTRIBUTE_LUCK] = 0;
            ASSERT_EQ(member.GetActualLuck(), 13);
            member.health = 1000;
        }
        hero.mana = 500;
        hero.uNumArmageddonCasts = 0;
        const int darkImmune = game.spawnMonster(ahead(500, -120), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
        const int physicalImmune = game.spawnMonster(ahead(500, 120), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
        for (int id : {darkImmune, physicalImmune})
            pActors[id].hp = 1000;
        pActors[darkImmune].monsterInfo.resDark = 200;
        pActors[physicalImmune].monsterInfo.resPhysical = 200;
        auto monsterHp = actorTapes.hps({darkImmune, physicalImmune});
        auto partyHp = charTapes.hps();
        auto inactiveHp = tapes.custom([&] { return inactive.health; });
        auto timer = tapes.custom([] { return pParty->armageddon_timer; });
        auto casts = charTapes.custom(0, [](const Character &body) { return body.uNumArmageddonCasts; });
        auto mp = charTapes.mp(0);
        test.startTaping();
        game.tick();
        game.castSpell(0, SPELL_DARK_ARMAGEDDON); // Actual book, school, spell selection and second-click confirmation.
        game.tick();
        ASSERT_GT(timer.max(), 0_ticks);
        for (int frame = 0; frame < 120 && pParty->armageddon_timer > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(pParty->armageddon_timer, 0_ticks);
        EXPECT_EQ(monsterHp.back(), std::vector<int>({fixed ? 1000 : 949, 949})); // Native rank1 +50, immune only to Dark.
        EXPECT_EQ(partyHp, tape({1000, 1000}, {949, 949})); // Native character switch has no Dark case; Luck still applies.
        EXPECT_EQ(inactiveHp, tape(777));
        EXPECT_EQ(casts.frontBack(), tape(static_cast<char>(0), static_cast<char>(1)));
        EXPECT_EQ(mp.delta(), -55);
        game.tick(8);
        EXPECT_EQ(monsterHp.back(), std::vector<int>({fixed ? 1000 : 949, 949}));
        EXPECT_EQ(partyHp.back(), std::vector<int>({949, 949}));
        EXPECT_EQ(casts.back(), 1);
        test.stopTaping();
    }
}

GAME_TEST(MM8GrayFaceSpells, LightBoltRealProjectileDoublesOnlyMM8UndeadBeforeResistanceAndLeavesSunrayUnchanged) {
    const bool initial = engine->config->gameplay.FixMM8LightBoltUndead.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8LightBoltUndead.setValue(initial));
    ASSERT_NO_FATAL_FAILURE(createAtPlane(game, CLASS_MM8_CLERIC));
    ASSERT_NO_FATAL_FAILURE(promoteCaster(game));
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_LIGHT, CombinedSkillValue(4, MASTERY_GRANDMASTER));
    hero.setSpellKnown(SPELL_LIGHT_LIGHT_BOLT);
    hero.setSpellKnown(SPELL_LIGHT_SUNRAY);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_LIGHT), CombinedSkillValue(4, MASTERY_GRANDMASTER));
    // Learned Light spells are natively free during12:00. Declare daylight outside that minute so every
    // actual cast independently witnesses its ordinary5/50SP fee, including the first matrix case.
    ASSERT_NO_FATAL_FAILURE(placeClock(game, Time::fromDays(pParty->GetPlayingTime().toDays() + 1) + Duration::fromHours(13)));
    for (SpellId spell : {SPELL_LIGHT_LIGHT_BOLT, SPELL_LIGHT_SUNRAY}) {
        for (int nativeMonster : {52, 91}) { // MM8 Vampire is undead; Cyclops is not, despite MM7's ID range.
            for (int resistance : {0, 50, 200}) {
                for (bool fixed : {true, false}) {
                    SCOPED_TRACE(fmt::format("spell={} nativeMonster={} resistance={} fixed={}",
                        std::to_underlying(spell), nativeMonster, resistance, fixed));
                    engine->config->gameplay.FixMM8LightBoltUndead.setValue(fixed);
                    for (Actor &actor : pActors)
                        actor.aiState = Removed;
                    ASSERT_NO_FATAL_FAILURE(settle(game));
                    hero.mana = 500;
                    Actor *target = game.spawnMonster(ahead(300), static_cast<MonsterId>(nativeMonster), SPAWN_DUMMY | SPAWN_FRIENDLY);
                    ASSERT_NE(target, nullptr);
                    const int id = target->id;
                    target->hp = 1000;
                    target->monsterInfo.resLight = resistance;
                    const Pid caster = mm8::worldCharacterSource(pParty->pCharacters, 0);
                    const SpriteId flying = spell == SPELL_LIGHT_LIGHT_BOLT ? SPRITE_SPELL_LIGHT_LIGHT_BOLT : SPRITE_SPELL_LIGHT_SUNRAY;
                    const SpriteId struck = static_cast<SpriteId>(std::to_underlying(flying) + 1);
                    auto flight = tapes.custom([=] {
                        return std::ranges::any_of(pSpriteObjects, [=](const SpriteObject &sprite) {
                            return sprite.uObjectDescID != 0 && sprite.spriteId == flying && sprite.spell_caster_pid == caster &&
                                sprite.spell_target_pid == Pid::actor(id);
                        });
                    });
                    auto impact = tapes.custom([=] {
                        return std::ranges::any_of(pSpriteObjects, [=](const SpriteObject &sprite) {
                            return sprite.uObjectDescID != 0 && sprite.spriteId == struck && sprite.spell_caster_pid == caster &&
                                sprite.spell_target_pid == Pid::actor(id) && (sprite.vPosition - pActors[id].pos).length() < pActors[id].radius + 128;
                        });
                    });
                    auto hp = actorTapes.hp(id);
                    test.startTaping();
                    game.tick();
                    ASSERT_FALSE(pParty->uCurrentHour == 12 && pParty->uCurrentMinute == 0);
                    game.castSpell(0, spell);
                    game.tick();
                    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                    game.pointMouseAtActor(id);
                    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
                    MaximumRandom maximum;
                    ScopedRollback<RandomEngine *> random(&grng, &maximum);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    for (int frame = 0; frame < 120 && !impact.contains(true); ++frame)
                        game.tick();
                    EXPECT_CONTAINS(flight, true);
                    ASSERT_TRUE(impact.contains(true)); // Immune targets must also receive the real selected projectile.
                    // Independent GOG rows: Light Bolt=rank d4; Sunray=20+rank d20. Max-face RNG makes these16/100.
                    int damage = spell == SPELL_LIGHT_LIGHT_BOLT ? 16 : 100;
                    if (spell == SPELL_LIGHT_LIGHT_BOLT && nativeMonster == 52 && fixed)
                        damage *= 2;
                    if (resistance == 200) {
                        damage = 0;
                    } else if (resistance != 0) {
                        for (int i = 0; i < 4; ++i)
                            damage /= 2; // Maximum random residue succeeds at all four native resistance checks.
                    }
                    EXPECT_EQ(hp.back(), 1000 - damage);
                    EXPECT_EQ(hero.mana, spell == SPELL_LIGHT_LIGHT_BOLT ? 495 : 450);
                    EXPECT_GT(hero.timeToRecovery, 0_ticks);
                    game.tick(4);
                    EXPECT_EQ(hp.back(), 1000 - damage); // Impact animation cannot apply the spell again.
                    test.stopTaping();
                }
            }
        }
    }
}

GAME_TEST(MM8GrayFaceSpells, WaitBeforeDawnUsesNightMinuteCacheOnlyWithFixAndNativeCacheExpiresAtNextMinute) {
    const bool initial = engine->config->gameplay.FixSunriseLight.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixSunriseLight.setValue(initial));
    ASSERT_NO_FATAL_FAILURE(createAtPlane(game, CLASS_MM8_KNIGHT));
    engine->config->debug.NoActors.setValue(true); // Declared encounter suppression; not an encounter-free campaign claim.
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixSunriseLight.setValue(fixed);
        // Seed only the clock/cache eligibility. Daytime and nighttime vectors are produced by ordinary frame rendering.
        pOutdoor->uLastSunlightUpdateMinute = -1;
        const Time day = Time::fromDays(pParty->GetPlayingTime().toDays() + 1);
        ASSERT_NO_FATAL_FAILURE(placeClock(game, day + Duration::fromHours(12)));
        ASSERT_EQ(pOutdoor->uLastSunlightUpdateMinute, 0);
        const Vec3f noon = pOutdoor->vSunlight;
        const int noonDimming = pOutdoor->max_terrain_dimming_level;
        ASSERT_NE(noon, Vec3f(1, 0, 0));
        ASSERT_NE(noonDimming, 20);
        ASSERT_NO_FATAL_FAILURE(placeClock(game, day + Duration::fromDays(1) + Duration::fromHours(4) + Duration::fromMinutes(50)));
        EXPECT_EQ(pOutdoor->vSunlight, noon);
        EXPECT_EQ(pOutdoor->uLastSunlightUpdateMinute, fixed ? 50 : 0);
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        game.pressGuiButton("Rest_Wait5Minutes");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        game.goToGame();
        game.tick(2);
        // Escape refreshes sunlight unconditionally. Close while still night so the 05:00 cache check remains real.
        ASSERT_EQ(pParty->uCurrentHour, 4);
        ASSERT_EQ(pParty->uCurrentMinute, 55);
        EXPECT_EQ(pOutdoor->vSunlight, noon);
        EXPECT_EQ(pOutdoor->uLastSunlightUpdateMinute, fixed ? 55 : 0);
        auto dawn = tapes.custom([] {
            return std::tuple(pParty->uCurrentHour, pParty->uCurrentMinute, pOutdoor->vSunlight,
                              pOutdoor->max_terrain_dimming_level, pOutdoor->uLastSunlightUpdateMinute);
        });
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1000 && (pParty->uCurrentHour != 5 || pParty->uCurrentMinute != 1); ++frame)
            game.tick();
        ASSERT_EQ(pParty->uCurrentHour, 5);
        ASSERT_EQ(pParty->uCurrentMinute, 1);
        const auto firstMinute = dawn.filter([](const auto &frame) { return std::get<0>(frame) == 5 && std::get<1>(frame) == 0; });
        ASSERT_FALSE(firstMinute.empty());
        for (const auto &[hour, minute, vector, dimming, cache] : firstMinute) {
            EXPECT_EQ(vector, fixed ? Vec3f(1, 0, 0) : noon);
            EXPECT_EQ(dimming, fixed ? 20 : noonDimming);
            EXPECT_EQ(cache, 0);
        }
        EXPECT_EQ(pOutdoor->uLastSunlightUpdateMinute, 1);
        EXPECT_NEAR(pOutdoor->vSunlight.x, std::cos(std::numbers::pi / 960), 0.000001);
        EXPECT_NEAR(pOutdoor->vSunlight.z, std::sin(std::numbers::pi / 960), 0.000001);
        EXPECT_EQ(pOutdoor->max_terrain_dimming_level, 19);
        test.stopTaping();
    }
}

GAME_TEST(MM8GrayFaceSpells, SouldrinkerDrainsOnlyMonstersWithinRangedAttackDepth) {
    // Souldrinker drained monsters far beyond the party, as far away as the mouse could identify them.
    AnyConfigEntry *range = engine->config->gameplay.entry("fix_mm8_souldrinker_range");
    const std::string initial = range ? range->string() : "";
    MM_AT_SCOPE_EXIT(if (range) range->setString(initial));
    ASSERT_NO_FATAL_FAILURE(createAtPlane(game, CLASS_MM8_NECROMANCER));
    ASSERT_NO_FATAL_FAILURE(promoteCaster(game));
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.maxSkillMastery(SKILL_DARK), MASTERY_GRANDMASTER);
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    hero.setSpellKnown(SPELL_DARK_SOULDRINKER);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (range)
            range->setString(fixed ? "true" : "false");
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(settle(game));
        hero.mana = 500;
        const int nearby = game.spawnMonster(ahead(2000, -200), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
        const int ranged = game.spawnMonster(ahead(4600), static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // Past the other mass spells, within a bow shot.
        const int distant = game.spawnMonster(ahead(6000, 200), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
        for (int id : {nearby, ranged, distant})
            pActors[id].hp = 1000;
        game.tick(); // Souldrinker drains the monsters drawn in the last frame.
        ASSERT_EQ(render->getActorsInViewport(engine->config->gameplay.MouseInfoDepthOutdoor.value()).size(), 3);
        auto hp = actorTapes.hps({nearby, ranged, distant});
        auto mp = charTapes.mp(0);
        test.startTaping();
        game.castSpell(0, SPELL_DARK_SOULDRINKER);
        for (int frame = 0; frame < 10 && hero.mana == 500; ++frame)
            game.tick();
        test.stopTaping();
        ASSERT_LT(mp.delta(), 0);
        EXPECT_EQ(hp.front(), std::vector<int>({1000, 1000, 1000}));
        EXPECT_LT(hp.slice(0).back(), 1000);
        EXPECT_LT(hp.slice(1).back(), 1000);
        EXPECT_EQ(hp.slice(2).back() < 1000, !fixed);
    }
}
