#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/GUIMessageQueue.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace {
MM8ForkState forkOf(const Party &party) {
    auto result = captureMM8ForkState(party, MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    std::ranges::sort(result.characters, {}, &MM8ForkCharacterState::instanceId);
    return result;
}

std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("Paid Fortune continuation requires its admitted disposable profile");
    auto result = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Paid Fortune continuation requires its valid primary checkpoint");
    return std::move(result->session);
}

void loadPaid(EngineController &game, std::string_view name, const MM8StagedSession &expected) {
    bool observed = false;
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    game.runGameRoutine([&] {
        mm8::testing::setRestorePreEventCheckpoint([&] {
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), expected.rng());
            EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
            EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(expected.party()));
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), ore_test::nativeItem(expected.party().pPickedItem));
            EXPECT_EQ(pParty->uNumGold, expected.party().uNumGold);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, expected.party().mm8GeneratedArtifacts);
            observed = true;
        });
    });
    loadClassProfile(game, name);
    ASSERT_TRUE(observed);
    EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
    EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(expected.party()));
}

void quicksave(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}
} // namespace

GAME_TEST(MM8FortunePaidProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(ore_test::prepareStorage(game));
    // Explicit storage/acquisition fixtures, native provider/topic/payment/reward execution only.
    // The spare must be in the selected bag so an accidental replay would really consume it.
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyBagOre(game, 0, 689));
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 689));
    const auto bag = ore_test::ownedItems(*pParty);
    const auto gold = pParty->uNumGold;
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    const auto pending = ore_test::pendingPaid();
    EXPECT_EQ(pending.second.treasureLevel, 4);
    EXPECT_EQ(pending.second.event, 594u);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bag);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(689)), 1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    EXPECT_EQ(ore_test::pendingPaid(), pending);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bag);
    game.goToGame();
    const auto fork = forkOf(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = saved("save000.mm8");
    EXPECT_EQ(forkOf(primary->party()), fork);
    EXPECT_EQ(ore_test::ownedItems(primary->party()), bag);
    EXPECT_EQ(primary->party().uNumGold, gold);
    EXPECT_EQ(primary->party().mm8Fortune.offers.at(pending.first), pending.second);
}

GAME_TEST(MM8FortunePaidProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadPaid(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    const auto bag = ore_test::ownedItems(*pParty);
    const auto fork = forkOf(*pParty);
    const auto gold = pParty->uNumGold;
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    // A second matching bag ore would expose an accidental replay of the already paid native event.
    ASSERT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(689)), 1);
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::ownedItems(*pParty), bag);
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortunePaidProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadPaid(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    const auto bag = ore_test::ownedItems(*pParty);
    const auto pending = ore_test::pendingPaid();
    const auto gold = pParty->uNumGold;
    auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    EXPECT_EQ(ore_test::popup()->mm8ReceiptKey(), pending.first);
    EXPECT_EQ(ore_test::pendingPaid(), pending);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bag);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
    const auto accepted = ore_test::pendingPaid();
    EXPECT_EQ(accepted.first, pending.first);
    EXPECT_EQ(accepted.second.treasureLevel, pending.second.treasureLevel);
    EXPECT_EQ(accepted.second.itemType, pending.second.itemType);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), accepted.second.currentOffer);
    EXPECT_EQ(ore_test::ownedItems(*pParty), bag);
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(accepted.first).consumed);
    EXPECT_EQ(pParty->uNumGold, gold);
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    const auto claimedBag = ore_test::ownedItems(*pParty);
    EXPECT_EQ(claimedBag.at(0).size(), bag.at(0).size() + 1);
    EXPECT_EQ(claimedBag.at(7), bag.at(7));
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(689)), 1);
    ASSERT_NO_FATAL_FAILURE(quicksave(game));
    const auto quick = saved("quicksave0.mm8");
    EXPECT_EQ(ore_test::ownedItems(quick->party()), claimedBag);
    EXPECT_EQ(forkOf(quick->party()), forkOf(*pParty));
    EXPECT_EQ(quick->party().uNumGold, gold);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
}

GAME_TEST(MM8FortunePaidProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = saved("save000.mm8");
    const auto quick = saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(loadPaid(game, "quicksave0.mm8", *quick));
    const auto claimedBag = ore_test::ownedItems(*pParty);
    EXPECT_EQ(claimedBag.at(0).size(), ore_test::ownedItems(primary->party()).at(0).size() + 1);
    EXPECT_EQ(claimedBag.at(7), ore_test::ownedItems(primary->party()).at(7));
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(689)), 1);
    ASSERT_EQ(pParty->mm8Fortune.offers.size(), 1u);
    EXPECT_TRUE(pParty->mm8Fortune.offers.begin()->second.consumed);
    EXPECT_EQ(pParty->mm8Fortune.offers.begin()->second.currentOffer, claimedBag.at(0).back());
    const auto fork = forkOf(*pParty);
    const auto gold = pParty->uNumGold;
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(ore_test::ownedItems(*pParty), claimedBag);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
