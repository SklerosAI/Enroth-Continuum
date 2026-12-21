#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "Engine/Graphics/Vis.h"
#include "MM8RecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Math/TrigLut.h"

namespace recovery = mm8_recovery_test;

GAME_TEST(MM8WeaponRecovery, ActualArtifactBowShotsUseEffectiveRankByDefaultAndStoredRankOnlyWhenDisabled) {
    const bool oldFix = engine->config->gameplay.FixMM8WeaponSkillRecovery.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8WeaponSkillRecovery.setValue(oldFix); engine->config->debug.NoDamage.setValue(oldDamage);
        random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    ASSERT_NO_FATAL_FAILURE(recovery::create(game));
    // Declared neutral combat placement, legal skills/equipment and durable paralyzed target. No acquisition claim.
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    // NoDamage still allows incoming hit recovery. Quiesce loaded original actors before adding the sole target.
    for (Actor &original : pActors)
        original.aiState = Removed;
    engine->config->debug.NoDamage.setValue(true);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats[ATTRIBUTE_SPEED] = 13;
    hero._statBonuses.fill(0);
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(4, MASTERY_EXPERT));
    ASSERT_GE(hero.maxSkillMastery(SKILL_BOW), MASTERY_EXPERT);
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    ASSERT_NE(bow, ITEM_NULL);
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, bow, std::to_underlying(ITEM_IDENTIFIED)));
    ASSERT_NO_FATAL_FAILURE(recovery::equip(game, bow));
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(517)].type, ITEM_TYPE_GAUNTLETS);
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(517), std::to_underlying(ITEM_IDENTIFIED)));
    ASSERT_NO_FATAL_FAILURE(recovery::equip(game, static_cast<ItemId>(517)));
    EXPECT_EQ(hero.getSkillValue(SKILL_BOW).level(), 4);
    EXPECT_EQ(hero.getActualSkillValue(SKILL_BOW).level(), 12);
    const int minimum = hero.GetRangedDamageMin();
    const int maximum = hero.GetRangedDamageMax();
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + facing * 1200, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    const int target = actor->id;
    actor->hp = actor->monsterInfo.hp = 10000;
    actor->monsterInfo.ac = 0; // Declared durable, unarmored target makes the independent hit-roll bound explicit.
    ASSERT_GT((actor->pos - pParty->pos).length() - actor->radius, 407.2f); // A uses the bow, never nearby melee.
    ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->playing_time + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
    std::array<Duration, 2> base, applied, peak;
    std::array<int, 2> damage;
    for (int branch = 0; branch < 2; ++branch) {
        const bool fixed = branch == 1;
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(recovery::waitReady(game));
        engine->config->gameplay.FixMM8WeaponSkillRecovery.setValue(fixed);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_BOW).level(), 12); // Damage's rank never follows the comparison flag.
        EXPECT_EQ(hero.GetRangedDamageMin(), minimum);
        EXPECT_EQ(hero.GetRangedDamageMax(), maximum);
        base[branch] = hero.GetAttackRecoveryTime(true);
        applied[branch] = debug_combat_recovery_mul * flt_debugrecmod3 * base[branch];
        auto timer = tapes.custom([] { return std::pair(pParty->pCharacters[0].timeToRecovery, pParty->GetPlayingTime()); });
        auto arrows = tapes.custom([] {
            return std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
                return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid.type() == OBJECT_Character;
            });
        });
        const int hp = pActors[target].hp;
        game.pointMouseAtActor(target);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
        // CalculateRangedDamageTo draws once per native bow die, followed by characterHitOrMiss. Its maximum roll
        // exceeds even the far-range AC0 threshold30. No observed seed or hit/miss bypass supplies the result.
        const int hitRange = 2 * hero.GetRangedAttack() + 30;
        const int dice = pItemTable->items[bow].damageDice;
        ASSERT_GT(pItemTable->items[bow].damageRoll, 0);
        ASSERT_GT(hitRange - 1, 30);
        ASSERT_GT(hitRange, dice + 2);
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, static_cast<uint32_t>(hitRange - dice - 2)});
        test.startTaping();
        game.tick(); // Record the initial state.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        const auto shot = std::ranges::find_if(timer, [](const auto &entry) { return entry.first > 0_ticks; });
        ASSERT_NE(shot, timer.end());
        ASSERT_NE(shot, timer.begin());
        peak[branch] = shot->first + (shot->second - std::prev(shot)->second); // The shot frame's own recovery pass runs after the attack.
        for (int frame = 0; frame < 150 && pActors[target].hp == hp; ++frame)
            game.tick();
        EXPECT_CONTAINS(arrows, true);
        damage[branch] = hp - pActors[target].hp;
        EXPECT_GT(damage[branch], 0);
        test.stopTaping();
    }
    EXPECT_EQ(base[0] - base[1], 8_ticks); // Independent native artifact+8/stored4 oracle, below neither recovery floor.
    EXPECT_EQ(peak[0] - peak[1], applied[0] - applied[1]); // The same bound reaches the actual committed shot timer.
    EXPECT_EQ(damage[0], damage[1]); // Same declared RNG, same effective damage in both policy settings.
    ASSERT_NO_FATAL_FAILURE(recovery::waitReady(game));
    hero.inventory.entry(ITEM_SLOT_GAUNTLETS)->flags |= ITEM_BROKEN; // Explicit failure witness, not a repair transaction.
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8WeaponSkillRecovery.setValue(fixed);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_BOW).level(), 4);
        EXPECT_EQ(hero.GetAttackRecoveryTime(true), base[0]);
    }
}

GAME_TEST(MM8WeaponRecovery, StandingPartyRecoversAtFullSpeedWithRunOn) {
    // A party standing still with the run toggle on recovered at half speed.
    const bool alwaysRun = engine->config->settings.AlwaysRun.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.AlwaysRun.setValue(alwaysRun));
    ASSERT_NO_FATAL_FAILURE(recovery::create(game));
    Character &hero = pParty->pCharacters[0];
    for (bool run : {true, false}) {
        SCOPED_TRACE(run);
        engine->config->settings.AlwaysRun.setValue(run);
        hero.timeToRecovery = Duration::fromMinutes(10); // Declared recovery fixture, longer than the wait.
        auto time = tapes.time();
        auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
        test.startTaping();
        game.tick(); // Record the initial state.
        game.tick();
        test.stopTaping();
        EXPECT_EQ(timer.front() - timer.back(), time.delta());
    }
}

GAME_TEST(MM8WeaponRecovery, RunningPartyRecoversAtHalfSpeed) {
    // A party running with the run toggle on recovers at half speed.
    const bool alwaysRun = engine->config->settings.AlwaysRun.value();
    MM_AT_SCOPE_EXIT(engine->config->settings.AlwaysRun.setValue(alwaysRun));
    ASSERT_NO_FATAL_FAILURE(recovery::create(game));
    engine->config->settings.AlwaysRun.setValue(true);
    Character &hero = pParty->pCharacters[0];
    hero.timeToRecovery = Duration::fromMinutes(10); // Declared recovery fixture, longer than the run.
    auto time = tapes.time();
    auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto position = tapes.custom([] { return pParty->pos; });
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(); // The party starts running.
    test.startTaping();
    game.tick(); // Record the initial state.
    pParty->_roundingDt = 0_ticks; // Halving carries an odd tick into the next frame.
    game.tick();
    test.stopTaping();
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_NE(position.front(), position.back());
    EXPECT_EQ(timer.front() - timer.back(), time.delta() / 2);
}
