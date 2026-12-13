#include <array>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8StolenRecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace {
void expectPending() {
    const int id = stolen_test::fixtureThief();
    ASSERT_TRUE(pActors[id].CanAct());
    EXPECT_EQ(pActors[id].monsterInfo.specialAttackType, SPECIAL_ATTACK_STEAL);
    stolen_test::expectFixtureRecord(pActors[id].items[0]);
    stolen_test::expectFixtureRecord(pActors[id].items[1]);
    EXPECT_NE(ore_test::nativeItem(pActors[id].items[0]), ore_test::nativeItem(pActors[id].items[1]));
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries()), 2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

void expectTransferred(const std::array<MM8ItemRecord, 2> &stolen) {
    const int id = stolen_test::fixtureThief();
    EXPECT_EQ(pActors[id].aiState, Removed);
    EXPECT_EQ(pActors[id].items[0].itemId, ITEM_NULL);
    EXPECT_EQ(pActors[id].items[1].itemId, ITEM_NULL);
    EXPECT_EQ(stolen_test::owned(stolen[0]), 1);
    EXPECT_EQ(stolen_test::owned(stolen[1]), 1);
    // Native full-bag transfer drops the first cursor item to the real world before retaining the second.
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), stolen[1]);
    EXPECT_TRUE(std::ranges::any_of(pSpriteObjects, [&](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL && ore_test::nativeItem(sprite.containing_item) == stolen[0];
    }));
}

void loadWithRecordedEngine(EngineController &game, std::string_view file, RandomEngineType expected) {
    const auto packet = stolen_test::staged(file);
    ASSERT_EQ(packet.rng().type, expected);
    if (expected == RANDOM_ENGINE_SEQUENTIAL)
        ASSERT_EQ(packet.rng().sequentialState, 98u);
    game.goToMainMenu();
    // Production restore requires the selected engine to match the file. Select only its type here, never its
    // saved state. Ordinary Load must restore the MT payload or exact sequential 98 endpoint through the real owner.
    application->component<EngineRandomComponent>()->setType(packet.rng().type);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, file));
}

std::array<MM8ItemRecord, 2> fixtureStolenFromFile(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(loadWithRecordedEngine(game, "save000.mm8", RANDOM_ENGINE_MERSENNE_TWISTER));
    expectPending();
    return {ore_test::nativeItem(pActors[stolen_test::fixtureThief()].items[0]), ore_test::nativeItem(pActors[stolen_test::fixtureThief()].items[1])};
}
} // namespace

GAME_TEST(MM8StolenRecoveryProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoActors.setValue(false);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_TRUE(engine->config->gameplay.FixMM8StolenItemRecovery.value());
    const int id = stolen_test::create(game);
    ASSERT_EQ(id, stolen_test::fixtureThief());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(stolen_test::stealTwo(game, id)); // Two real AI transfers under the declared theft program, not seeded slots.
    const auto first = ore_test::nativeItem(pActors[id].items[0]);
    const auto second = ore_test::nativeItem(pActors[id].items[1]);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(loadWithRecordedEngine(game, "save000.mm8", RANDOM_ENGINE_MERSENNE_TWISTER));
    expectPending();
    EXPECT_EQ(ore_test::nativeItem(pActors[stolen_test::fixtureThief()].items[0]), first);
    EXPECT_EQ(ore_test::nativeItem(pActors[stolen_test::fixtureThief()].items[1]), second);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8StolenRecoveryProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoActors.setValue(false);
    ASSERT_TRUE(engine->config->gameplay.FixMM8StolenItemRecovery.value());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto stolen = fixtureStolenFromFile(game);
    ASSERT_NO_FATAL_FAILURE(stolen_test::kill(game, stolen_test::fixtureThief())); // Earned corpse, ordinary real attacks and native death.
    ASSERT_NO_FATAL_FAILURE(stolen_test::fillBag());
    const auto gold = pParty->GetGold();
    const std::string name = pItemTable->items[pActors[stolen_test::fixtureThief()].items[0].itemId].unidentifiedName;
    engine->_statusBar->clearAll();
    auto status = tapes.statusBar();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(stolen_test::take(game, stolen_test::fixtureThief()));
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
    engine->config->debug.NoActors.setValue(false);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto stolen = fixtureStolenFromFile(game);
    ASSERT_NO_FATAL_FAILURE(loadWithRecordedEngine(game, "quicksave0.mm8", RANDOM_ENGINE_SEQUENTIAL));
    expectTransferred(stolen);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState().type, RANDOM_ENGINE_SEQUENTIAL);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState().sequentialState, 98u);
    const auto gold = pParty->GetGold();
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.runGameRoutine([] { pActors[stolen_test::fixtureThief()].LootActor(); }); // Explicit stale queued callback refusal, after genuine UI recovery.
    expectTransferred(stolen);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
