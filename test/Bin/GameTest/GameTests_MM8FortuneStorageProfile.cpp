#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8StorageProfileTestHelpers.h"

static int numberOf(const MM8ItemRecord &item) {
    return static_cast<int>(item.rawDword(MM8ItemDword::NUMBER));
}

static int corpsesOnTheMap() {
    return static_cast<int>(std::ranges::count(pActors, Dead, &Actor::aiState));
}

static void expectAllThreeMods() {
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
}

static std::unique_ptr<MM8StagedSession> savedWithCollectionAndStorage(std::string_view name) {
    // Reads a save whose schema declares both the collection and the storage capability.
    MM8SaveEnvelope packet;
    deserialize(ufs->read(fmt::format("saves/{}", name)), &packet);
    const auto features = readMM8SessionSchema(packet.read(MM8_SESSION_SCHEMA_ENTRY), GameTitle::MM8);
    if (!features.requiresCollection || !features.requiresStorage)
        throw Exception("Combined Fortune profile requires both the collection and the storage capability");
    return fortune_test::saved(name);
}

static artifact_test::Source previewOrdinaryItem(EngineController &game, int actor) {
    // Opens a corpse preview whose first roll misses the artifact draw.
    ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, actor));
    const auto generated = pParty->mm8GeneratedArtifacts;
    gameTimer->setPaused(true); // Isolate the input transaction from unrelated world draws.
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 4}); // Drop roll 5, then artifact roll 6, which misses.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_NE(ore_test::popup(), nullptr);
    const auto key = ore_test::popup()->mm8ReceiptKey();
    const auto receipt = pParty->mm8Fortune.offers.at(key);
    EXPECT_EQ(receipt.kind, mm8::FortuneSource::Corpse);
    EXPECT_GT(numberOf(receipt.currentOffer), 0);
    EXPECT_LT(mm8::artifactCollectionIndex(static_cast<ItemId>(numberOf(receipt.currentOffer))), 0);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    return {key, receipt};
}

static void rerollToArtifact(EngineController &game, const std::string &key, const std::array<bool, 43> &collected, int artifact) {
    // Rerolls the open corpse preview from the artifact RNG input and checks that it shows the expected artifact.
    ASSERT_TRUE(monsterLootPopupOpen());
    ASSERT_EQ(ore_test::popup()->mm8ReceiptKey(), key);
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto items = ore_test::ownedItems(*pParty);
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifact_test::artifactInput()); // Drop roll 0, artifact roll 1, then available artifact 2.
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(numberOf(pParty->mm8Fortune.offers.at(key).currentOffer), artifact);
    EXPECT_FALSE(pParty->mm8Fortune.offers.at(key).consumed);
    EXPECT_EQ(random->captureGameplayState(), artifact_test::artifactEndpoint());
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_TRUE(pParty->mm8ArtifactCollection.initialized);
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

static MM8ItemRecord takeArtifact(EngineController &game, const std::string &key, int actor, int artifact) {
    // Takes the open corpse offer with the Take button and checks that the artifact is collected once.
    const auto offer = pParty->mm8Fortune.offers.at(key).currentOffer;
    EXPECT_EQ(numberOf(offer), artifact);
    auto collected = pParty->mm8ArtifactCollection.collected;
    auto generated = pParty->mm8GeneratedArtifacts;
    EXPECT_FALSE(collected[artifact - 500]);
    const auto items = ore_test::ownedItems(*pParty);
    const auto stash = pParty->mm8Storage;
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    collected[artifact - 500] = true;
    generated[artifact - 500] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), offer);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pActors[actor].aiState, Removed);
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(key));
    game.goToGame();
    gameTimer->setPaused(false); // End the transaction-only pause of the preview fixture.
    return offer;
}

static void visitTempleWithoutRefill(EngineController &game) {
    // Walks into the Abandoned Temple and back onto Dagger Wound Island, whose refill interval has not passed.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto sources = artifact_test::sources(*pParty);
    const int corpses = corpsesOnTheMap();
    const auto respawns = pOutdoor->ddm.respawnCount;
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv"))); // The temple's entrance.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island)); // The temple's exit.
    EXPECT_EQ(pOutdoor->ddm.respawnCount, respawns);
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(artifact_test::sources(*pParty), sources);
    EXPECT_EQ(corpsesOnTheMap(), corpses);
}

static void restoreGameplayRandom(EngineController &game, const GameplayRandomState &state) {
    // Puts back the gameplay engine that a sequential fixture replaced.
    game.runGameRoutine([&] {
        auto *random = application->component<EngineRandomComponent>();
        random->setType(state.type);
        random->restoreGameplayState(state);
    });
}

GAME_TEST(MM8FortuneStorageProfile, DISABLED_WriteProfile) {
    // An artifact a Fortune reroll offered should be collected once on Take, and a second corpse should offer another.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(expectAllThreeMods());
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto originalRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto actors = artifact_test::prepareCorpses(game);
    const auto owned = storage_profile::ownedArtifacts(*pParty);
    const int first = artifact_test::expectedArtifact(owned);
    const auto ordinary = previewOrdinaryItem(game, actors[0]);
    ASSERT_NO_FATAL_FAILURE(rerollToArtifact(game, ordinary.first, owned, first));
    const auto taken = takeArtifact(game, ordinary.first, actors[0], first);
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{taken});
    const auto collected = pParty->mm8ArtifactCollection.collected;
    ASSERT_TRUE(collected[first - 500]);
    const auto pending = artifact_test::preview(game, actors[1], collected);
    EXPECT_NE(numberOf(pending.second.currentOffer), first); // The same RNG input now skips the collected artifact.
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    EXPECT_EQ(corpsesOnTheMap(), 1);
    ASSERT_NO_FATAL_FAILURE(restoreGameplayRandom(game, originalRandom));
    ASSERT_NO_FATAL_FAILURE(visitTempleWithoutRefill(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = savedWithCollectionAndStorage("save000.mm8");
    EXPECT_EQ(saved->party().mm8Storage, std::vector<MM8ItemRecord>{taken});
    EXPECT_EQ(saved->party().mm8ArtifactCollection, pParty->mm8ArtifactCollection);
    EXPECT_EQ(saved->party().mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
    EXPECT_EQ(artifact_test::sources(saved->party()), std::vector<artifact_test::Source>{pending});
}

GAME_TEST(MM8FortuneStorageProfile, DISABLED_ContinueProfile) {
    // After a fresh load and a refill, a new corpse should never offer an artifact that is already in storage.
    ASSERT_NO_FATAL_FAILURE(expectAllThreeMods());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = savedWithCollectionAndStorage("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    const auto originalRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_EQ(pParty->mm8Storage.size(), 1u);
    const int first = numberOf(pParty->mm8Storage[0]);
    ASSERT_TRUE(pParty->mm8ArtifactCollection.collected.at(first - 500));
    const auto pending = artifact_test::sources(*pParty);
    ASSERT_EQ(pending.size(), 1u);
    const int second = numberOf(pending[0].second.currentOffer);
    EXPECT_EQ(second, artifact_test::expectedArtifact(pParty->mm8ArtifactCollection.collected));
    EXPECT_EQ(corpsesOnTheMap(), 1); // The corpse that paid out is gone, the one with the pending offer is still there.
    const Vec3f field = pActors[artifact_test::actorFor(pending[0])].pos;

    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, pending[0], true));
    ASSERT_NO_FATAL_FAILURE(rerollToArtifact(game, pending[0].first, pParty->mm8ArtifactCollection.collected, second));
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    ASSERT_NO_FATAL_FAILURE(restoreGameplayRandom(game, originalRandom));
    ASSERT_NO_FATAL_FAILURE(storage_profile::visitParkedMap(game));

    game.teleportTo(engine->_currentLoadedMapId, field - Vec3f(300, 0, 0), 0); // Back to where the first corpses lay.
    const auto actors = artifact_test::prepareCorpses(game);
    const auto offer = artifact_test::preview(game, actors[0], pParty->mm8ArtifactCollection.collected);
    EXPECT_EQ(numberOf(offer.second.currentOffer), second); // The retired offer reserved nothing.
    const auto taken = takeArtifact(game, offer.first, actors[0], second);
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_EQ(pParty->mm8Storage, (std::vector<MM8ItemRecord>{primary->party().mm8Storage[0], taken}));
    const auto last = artifact_test::preview(game, actors[1], pParty->mm8ArtifactCollection.collected);
    EXPECT_NE(numberOf(last.second.currentOffer), first);
    EXPECT_NE(numberOf(last.second.currentOffer), second);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    EXPECT_EQ(corpsesOnTheMap(), 1);

    ASSERT_NO_FATAL_FAILURE(restoreGameplayRandom(game, originalRandom));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto saved = savedWithCollectionAndStorage("save000.mm8");
    EXPECT_EQ(saved->party().mm8Storage, pParty->mm8Storage);
    EXPECT_EQ(saved->party().mm8ArtifactCollection, pParty->mm8ArtifactCollection);
    EXPECT_EQ(saved->party().mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
    EXPECT_EQ(artifact_test::sources(saved->party()), std::vector<artifact_test::Source>{last});
    ASSERT_NE(saved->outdoorDelta(), nullptr);
    ASSERT_NE(primary->outdoorDelta(), nullptr);
    EXPECT_EQ(saved->outdoorDelta()->header.info.respawnCount, primary->outdoorDelta()->header.info.respawnCount + 1);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneStorageProfile, DISABLED_VerifyRetainedProfile) {
    // A fresh process should keep both stored artifacts collected, so the pending offer can never reroll into either.
    ASSERT_NO_FATAL_FAILURE(expectAllThreeMods());
    const auto files = storage_profile::files(false);
    const auto saved = savedWithCollectionAndStorage("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_EQ(pParty->mm8Storage.size(), 2u);
    const int first = numberOf(pParty->mm8Storage[0]);
    const int second = numberOf(pParty->mm8Storage[1]);
    EXPECT_NE(first, second);
    const auto collected = pParty->mm8ArtifactCollection.collected;
    EXPECT_TRUE(collected.at(first - 500));
    EXPECT_TRUE(collected.at(second - 500));
    const auto pending = artifact_test::sources(*pParty);
    ASSERT_EQ(pending.size(), 1u);
    const int last = numberOf(pending[0].second.currentOffer);
    EXPECT_EQ(last, artifact_test::expectedArtifact(collected));
    EXPECT_EQ(corpsesOnTheMap(), 1);

    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, pending[0], true));
    ASSERT_NO_FATAL_FAILURE(rerollToArtifact(game, pending[0].first, collected, last));
    const auto stash = pParty->mm8Storage;
    ASSERT_NO_FATAL_FAILURE(takeArtifact(game, pending[0].first, artifact_test::actorFor(pending[0]), last));
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_TRUE(artifact_test::sources(*pParty).empty());
    EXPECT_EQ(corpsesOnTheMap(), 0);
    ASSERT_NO_FATAL_FAILURE(storage_profile::expectFiles(files));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}
