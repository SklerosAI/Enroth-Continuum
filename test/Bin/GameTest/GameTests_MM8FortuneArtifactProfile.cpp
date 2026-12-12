#include <algorithm>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "GUI/GUIMessageQueue.h"
#include "Library/Platform/Application/PlatformApplication.h"

GAME_TEST(MM8FortuneArtifactProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto originalRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto actors = artifact_test::prepareCorpses(game);
    const auto ledger = pParty->mm8GeneratedArtifacts;
    const auto items = ore_test::ownedItems(*pParty);
    const auto first = artifact_test::preview(game, actors[0]);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const auto second = artifact_test::preview(game, actors[1]);
    EXPECT_NE(first.first, second.first);
    EXPECT_EQ(first.second.currentOffer, second.second.currentOffer); // Same native RNG input, two genuine producers.
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    // Controlled native artifact rolls use the sequential fixture. Restore the original gameplay engine before
    // the ordinary file boundary, so a fresh default process retains the same selected-engine admission policy.
    game.runGameRoutine([&] {
        auto *random = application->component<EngineRandomComponent>();
        random->setType(originalRandom.type);
        random->restoreGameplayState(originalRandom);
    });
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    const auto sources = artifact_test::sources(primary->party());
    ASSERT_EQ(sources.size(), 2u);
    EXPECT_EQ(sources[0], first);
    EXPECT_EQ(sources[1], second);
    EXPECT_EQ(primary->party().mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(ore_test::ownedItems(primary->party()), items);
}

GAME_TEST(MM8FortuneArtifactProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    const auto sources = artifact_test::sources(*pParty);
    ASSERT_EQ(sources.size(), 2u);
    const auto items = ore_test::ownedItems(*pParty);
    const auto ledger = pParty->mm8GeneratedArtifacts;
    const auto gold = pParty->uNumGold;
    for (const auto &source : sources)
        ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, source, false));
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneArtifactProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    const auto sources = artifact_test::sources(*pParty);
    ASSERT_EQ(sources.size(), 2u);
    const auto items = ore_test::ownedItems(*pParty);
    const auto gold = pParty->uNumGold;
    const int artifact = sources[0].second.currentOffer.rawDword(MM8ItemDword::NUMBER);
    ASSERT_GE(artifact, 500);
    ASSERT_LE(artifact, 542);
    auto ledger = pParty->mm8GeneratedArtifacts;
    ASSERT_FALSE(ledger[artifact - 500]);
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, sources[0], true));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    ledger[artifact - 500] = true;
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), sources[0].second.currentOffer);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pActors[artifact_test::actorFor(sources[0])].aiState, Removed);
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(sources[0].first));
    EXPECT_EQ(pParty->mm8Fortune.offers.at(sources[1].first), sources[1].second);
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    gameTimer->setPaused(false); // End the transaction-only pause before the ordinary F5 boundary.
    const auto claimedItems = ore_test::ownedItems(*pParty);
    EXPECT_EQ(claimedItems.at(0).size(), items.at(0).size() + 1);
    EXPECT_EQ(std::ranges::count(claimedItems.at(0), sources[0].second.currentOffer),
        std::ranges::count(items.at(0), sources[0].second.currentOffer) + 1);
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(quick->party().mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(ore_test::ownedItems(quick->party()), claimedItems);
    EXPECT_EQ(quick->party().mm8Fortune.offers.at(sources[1].first), sources[1].second);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
}

GAME_TEST(MM8FortuneArtifactProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    const auto quick = fortune_test::saved("quicksave0.mm8");
    const auto originalSources = artifact_test::sources(primary->party());
    ASSERT_EQ(originalSources.size(), 2u);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    const auto sources = artifact_test::sources(*pParty);
    ASSERT_EQ(sources.size(), 1u);
    EXPECT_EQ(sources[0], originalSources[1]);
    const int artifact = sources[0].second.currentOffer.rawDword(MM8ItemDword::NUMBER);
    ASSERT_GE(artifact, 500);
    ASSERT_LE(artifact, 542);
    ASSERT_TRUE(pParty->mm8GeneratedArtifacts[artifact - 500]);
    const auto items = ore_test::ownedItems(*pParty);
    const auto gold = pParty->uNumGold;
    const auto ledger = pParty->mm8GeneratedArtifacts;
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, sources[0], true));
    auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(sources[0].first), sources[0].second);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    const auto next = pParty->mm8Fortune.offers.at(sources[0].first);
    EXPECT_NE(next.currentOffer.rawDword(MM8ItemDword::NUMBER), artifact);
    EXPECT_EQ(next.treasureLevel, sources[0].second.treasureLevel);
    EXPECT_EQ(next.itemType, sources[0].second.itemType);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), next.currentOffer);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_TRUE(pParty->mm8GeneratedArtifacts[artifact - 500]);
    EXPECT_EQ(pParty->uNumGold, gold);
    gameTimer->setPaused(false);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
