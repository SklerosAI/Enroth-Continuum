#include <array>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8StolenRecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace {
void expectPending() {
    ASSERT_EQ(pActors.size(), 1);
    ASSERT_TRUE(pActors[0].CanAct());
    EXPECT_EQ(pActors[0].monsterInfo.specialAttackType, SPECIAL_ATTACK_STEAL);
    stolen_test::expectFixtureRecord(pActors[0].items[0]);
    stolen_test::expectFixtureRecord(pActors[0].items[1]);
    EXPECT_NE(ore_test::nativeItem(pActors[0].items[0]), ore_test::nativeItem(pActors[0].items[1]));
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries()), 2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

void expectTransferred(const std::array<MM8ItemRecord, 2> &stolen) {
    ASSERT_EQ(pActors.size(), 1);
    EXPECT_EQ(pActors[0].aiState, Removed);
    EXPECT_EQ(pActors[0].items[0].itemId, ITEM_NULL);
    EXPECT_EQ(pActors[0].items[1].itemId, ITEM_NULL);
    EXPECT_EQ(stolen_test::owned(stolen[0]), 1);
    EXPECT_EQ(stolen_test::owned(stolen[1]), 1);
    // Native full-bag transfer drops the first cursor item to the real world before retaining the second.
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), stolen[1]);
    EXPECT_TRUE(std::ranges::any_of(pSpriteObjects, [&](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL && ore_test::nativeItem(sprite.containing_item) == stolen[0];
    }));
}

std::array<MM8ItemRecord, 2> fixtureStolenFromFile(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    expectPending();
    return {ore_test::nativeItem(pActors[0].items[0]), ore_test::nativeItem(pActors[0].items[1])};
}
} // namespace

GAME_TEST(MM8StolenRecoveryProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_TRUE(engine->config->gameplay.FixMM8StolenItemRecovery.value());
    const int id = stolen_test::create(game);
    ASSERT_EQ(id, 0);
    ASSERT_NO_FATAL_FAILURE(stolen_test::stealTwo(game, id)); // Two actual native special-attack transfers, not seeded monster slots.
    const auto first = ore_test::nativeItem(pActors[id].items[0]);
    const auto second = ore_test::nativeItem(pActors[id].items[1]);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    expectPending();
    EXPECT_EQ(ore_test::nativeItem(pActors[0].items[0]), first);
    EXPECT_EQ(ore_test::nativeItem(pActors[0].items[1]), second);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8StolenRecoveryProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMM8StolenItemRecovery.value());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto stolen = fixtureStolenFromFile(game);
    ASSERT_NO_FATAL_FAILURE(stolen_test::kill(game, 0)); // Earned corpse, ordinary real attacks and native death.
    ASSERT_NO_FATAL_FAILURE(stolen_test::fillBag());
    const auto gold = pParty->GetGold();
    const std::string name = pItemTable->items[pActors[0].items[0].itemId].unidentifiedName;
    engine->_statusBar->clearAll();
    auto status = tapes.statusBar();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(stolen_test::take(game, 0));
    EXPECT_TRUE(std::ranges::any_of(status, [&](const std::string &text) { return text.find(name) != std::string::npos; }));
    test.stopTaping();
    expectTransferred(stolen);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState().sequentialState, 98u);
    ASSERT_NO_FATAL_FAILURE(stolen_test::quicksave(game));
    const auto quick = stolen_test::staged("quicksave0.mm8");
    EXPECT_EQ(quick.rng().type, RANDOM_ENGINE_SEQUENTIAL);
    EXPECT_EQ(quick.rng().sequentialState, 98u);
    EXPECT_EQ(ore_test::nativeItem(quick.party().pPickedItem), stolen[1]);
    EXPECT_EQ(quick.party().GetGold(), gold);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8StolenRecoveryProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto stolen = fixtureStolenFromFile(game);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    expectTransferred(stolen);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState().type, RANDOM_ENGINE_SEQUENTIAL);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState().sequentialState, 98u);
    const auto gold = pParty->GetGold();
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.runGameRoutine([] { pActors[0].LootActor(); }); // Explicit stale queued callback refusal, after genuine UI recovery.
    expectTransferred(stolen);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
