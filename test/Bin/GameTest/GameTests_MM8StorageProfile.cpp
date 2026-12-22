#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8StorageProfileTestHelpers.h"
#include "GUI/GUIMessageQueue.h"

GAME_TEST(MM8StorageProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto originalRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto actors = artifact_test::prepareCorpses(game);
    mm8::initializeArtifactCollection(pParty);
    const auto initial = pParty->mm8ArtifactCollection;
    ASSERT_EQ(initial.collected, storage_profile::ownedArtifacts(*pParty)); // Include any real inactive native owners.
    const auto first = artifact_test::preview(game, actors[0], initial.collected);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const auto second = artifact_test::preview(game, actors[1], initial.collected);
    ASSERT_EQ(first.second.currentOffer, second.second.currentOffer);
    EXPECT_EQ(pParty->mm8ArtifactCollection, initial);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, first, true));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    const auto artifact = ore_test::nativeItem(pParty->pPickedItem);
    ASSERT_EQ(artifact, first.second.currentOffer);
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, second, true));
    ASSERT_EQ(ore_test::nativeItem(pParty->pPickedItem), artifact);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), artifact);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(second.first), second.second);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{artifact});

    game.runGameRoutine([&] {
        // Real native generation/acquisition with an explicit RNG input, then an explicit loss fixture.
        auto *random = application->component<EngineRandomComponent>();
        const auto original = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, UINT32_MAX});
        Item lost;
        ASSERT_TRUE(lost.GenerateArtifact());
        ASSERT_NE(lost.itemId, static_cast<ItemId>(artifact.rawDword(MM8ItemDword::NUMBER)));
        pParty->setHoldingItem(lost);
        EXPECT_TRUE(pParty->mm8ArtifactCollection.collected[std::to_underlying(lost.itemId) - 500]);
        (void)pParty->takeHoldingItem();
        Item opaque;
        applyMM8ItemFields(storage_profile::opaqueItem(), mm8::liveItemDefinition(static_cast<ItemId>(54)), &opaque);
        pParty->setHoldingItem(opaque); // Declared item/raw-padding setup, not a natural reward claim.
    });
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectState(*pParty, storage_profile::CorpseSource::Pending));
    gameTimer->setPaused(false);
    // Controlled native artifact rolls use the sequential fixture. Restore the original gameplay engine before
    // the ordinary file boundary, so a fresh default process retains the same selected-engine admission policy.
    game.runGameRoutine([&] {
        auto *random = application->component<EngineRandomComponent>();
        random->setType(originalRandom.type);
        random->restoreGameplayState(originalRandom);
    });
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true)); // Ordinary Save menu establishes the incoming primary.
    const auto saved = storage_profile::saved("save000.mm8", storage_profile::CorpseSource::Pending);
    EXPECT_EQ(saved->party().mm8Storage, pParty->mm8Storage);
    EXPECT_EQ(saved->party().mm8ArtifactCollection, pParty->mm8ArtifactCollection);
}

GAME_TEST(MM8StorageProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = storage_profile::saved("save000.mm8", storage_profile::CorpseSource::Pending);
    const auto files = storage_profile::files(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectState(*pParty, storage_profile::CorpseSource::Pending));
    const auto retired = artifact_test::sources(*pParty).at(0);
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    const auto items = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(storage_profile::withdraw(game, 1));
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositInventory(game, storage_profile::opaqueItem()));
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_NO_FATAL_FAILURE(storage_profile::refusePending(game));
    ASSERT_NO_FATAL_FAILURE(storage_profile::visitParkedMap(game));
    ASSERT_NO_FATAL_FAILURE(storage_profile::refusePriorGeneration(retired));
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = storage_profile::saved("quicksave0.mm8", storage_profile::CorpseSource::Retired);
    EXPECT_EQ(quick->party().mm8Storage, stash);
    EXPECT_EQ(quick->party().mm8ArtifactCollection, collection);
    ASSERT_NE(quick->outdoorDelta(), nullptr);
    ASSERT_NE(primary->outdoorDelta(), nullptr);
    EXPECT_EQ(quick->outdoorDelta()->header.info.respawnCount, primary->outdoorDelta()->header.info.respawnCount + 1);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectFiles(files));
}

GAME_TEST(MM8StorageProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = storage_profile::saved("quicksave0.mm8", storage_profile::CorpseSource::Retired);
    const auto files = storage_profile::files(true);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectState(*pParty, storage_profile::CorpseSource::Retired));
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    ASSERT_NO_FATAL_FAILURE(storage_profile::withdraw(game, 0));
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositInventory(game, stash[0]));
    EXPECT_EQ(pParty->mm8Storage, (std::vector<MM8ItemRecord>{stash[1], stash[0]}));
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection); // A transfer does not reopen or recollect an artifact.
    EXPECT_TRUE(artifact_test::sources(*pParty).empty());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectFiles(files));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8StorageProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_FALSE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_FALSE(mm8::mods::storageEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = storage_profile::saved("quicksave0.mm8", storage_profile::CorpseSource::Retired);
    const auto files = storage_profile::files(true);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectState(*pParty, storage_profile::CorpseSource::Retired));
    const auto fork = fortune_test::forkOf(*pParty);
    const auto items = ore_test::ownedItems(*pParty);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    // Explicit API refusal witness only; no disabled UI transaction is claimed.
    EXPECT_FALSE(mm8::withdrawStorageItem(pParty, 0, mm8SessionBackingGeneration(), pParty->mm8StorageRevision));
    EXPECT_EQ(fortune_test::forkOf(*pParty), fork);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    EXPECT_TRUE(std::ranges::none_of(pGUIWindow_CurrentMenu->vButtons, [](const GUIButton *button) {
        return button->id == "SessionMods_Storage";
    }));
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(artifact_test::sources(*pParty).empty());
    EXPECT_EQ(fortune_test::forkOf(*pParty), fork);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectFiles(files));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8StorageProfile, DISABLED_ContinueDisabledProfile) {
    ASSERT_FALSE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_FALSE(mm8::mods::storageEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = storage_profile::saved("quicksave0.mm8", storage_profile::CorpseSource::Retired);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto items = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto disabled = storage_profile::saved("save000.mm8", storage_profile::CorpseSource::Retired);
    EXPECT_EQ(disabled->party().mm8Storage, stash);
    EXPECT_EQ(disabled->party().mm8ArtifactCollection, collection);
    EXPECT_EQ(disabled->party().mm8GeneratedArtifacts, generated);
    EXPECT_EQ(ore_test::ownedItems(disabled->party()), items);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
}

GAME_TEST(MM8StorageProfile, DISABLED_VerifyReenabledProfile) {
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    const auto before = storage_profile::files(true);
    const auto disabled = storage_profile::saved("save000.mm8", storage_profile::CorpseSource::Retired);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *disabled));
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectState(*pParty, storage_profile::CorpseSource::Retired));
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    ASSERT_NO_FATAL_FAILURE(storage_profile::withdraw(game, 0));
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositInventory(game, stash[0]));
    EXPECT_EQ(pParty->mm8Storage, (std::vector<MM8ItemRecord>{stash[1], stash[0]}));
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_TRUE(artifact_test::sources(*pParty).empty());
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectFiles(before));
}
