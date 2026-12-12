#include <array>
#include <cstdint>

#include "Testing/Game/GameTest.h"
#include "MM8RecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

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
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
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
    Actor *actor = game.spawnMonster(pParty->pos + Vec3f(0, 600, 0), static_cast<MonsterId>(4), SPAWN_DUMMY);
    const int target = actor->id;
    actor->hp = actor->monsterInfo.hp = 10000;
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
        auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
        const int hp = pActors[target].hp;
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 10});
        test.startTaping();
        game.pointMouseAtActor(target);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        ASSERT_GT(timer.max(), 0_ticks);
        peak[branch] = timer.max();
        for (int frame = 0; frame < 150 && pActors[target].hp == hp; ++frame)
            game.tick();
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
