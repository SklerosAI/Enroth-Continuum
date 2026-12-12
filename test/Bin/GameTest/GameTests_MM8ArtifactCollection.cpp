#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Mods/PrivateMods.h"
#include "GUI/GUIMessageQueue.h"
#include "Utility/ScopeGuard.h"

namespace {
struct ArtifactCollectionFlag {
    std::optional<std::string> previous;
    std::optional<std::string> previousFortune;
    explicit ArtifactCollectionFlag(bool enabled) {
        if (const char *value = std::getenv("ENROTH_MM8_ALL_ARTIFACTS"))
            previous = value;
        if (const char *value = std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL"))
            previousFortune = value;
        set(enabled);
        ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", "1", 1);
    }
    void set(bool enabled) { ::setenv("ENROTH_MM8_ALL_ARTIFACTS", enabled ? "1" : "0", 1); }
    ~ArtifactCollectionFlag() {
        closeMonsterLootPopup();
        if (previous)
            ::setenv("ENROTH_MM8_ALL_ARTIFACTS", previous->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_ALL_ARTIFACTS");
        if (previousFortune)
            ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", previousFortune->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    }
};
} // namespace

GAME_TEST(MM8ArtifactCollection, NativeExhaustionReopensOnlyUncollectedArtifactsAndPhysicalAcquisitionSurvivesLossAndDisable) {
    ArtifactCollectionFlag flag(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    game.runGameRoutine([&] {
        // Declared exhausted-native-ledger fixture, not a claim of naturally finding all artifacts.
        pParty->mm8GeneratedArtifacts.fill(true);
        const auto generated = pParty->mm8GeneratedArtifacts;
        ASSERT_FALSE(pParty->mm8ArtifactCollection.initialized);
        auto *random = application->component<EngineRandomComponent>();
        const auto original = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        const GameplayRandomState firstAvailable = {RANDOM_ENGINE_SEQUENTIAL, {}, UINT32_MAX};
        random->restoreGameplayState(firstAvailable);
        Item unavailable;
        mm8::setItemIdIntoNull(&unavailable, static_cast<ItemId>(54));
        const auto seed = ore_test::nativeItem(unavailable);
        EXPECT_FALSE(unavailable.GenerateArtifact());
        EXPECT_EQ(ore_test::nativeItem(unavailable), seed);
        EXPECT_EQ(random->captureGameplayState(), firstAvailable);
        EXPECT_FALSE(pParty->mm8ArtifactCollection.initialized); // Native mode does not adopt generated bits.

        flag.set(true);
        pParty->mm8GeneratedArtifacts[0] = false; // A newly generated artifact must still reserve its honest native bit.
        Item discarded;
        ASSERT_TRUE(discarded.GenerateArtifact());
        EXPECT_EQ(discarded.itemId, static_cast<ItemId>(500));
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        ASSERT_TRUE(pParty->mm8ArtifactCollection.initialized);
        EXPECT_TRUE(std::ranges::none_of(pParty->mm8ArtifactCollection.collected, [](bool value) { return value; }));
        const auto beforeAcquisition = pParty->mm8ArtifactCollection;
        random->restoreGameplayState(firstAvailable);
        Item repeated;
        ASSERT_TRUE(repeated.GenerateArtifact());
        EXPECT_EQ(ore_test::nativeItem(repeated), ore_test::nativeItem(discarded));
        EXPECT_EQ(pParty->mm8ArtifactCollection, beforeAcquisition); // Generation/discard never records collection.

        std::array<bool, 43> acquired = {};
        for (int index = 0; index < 43; ++index) {
            random->restoreGameplayState(firstAvailable);
            Item item;
            ASSERT_TRUE(item.GenerateArtifact());
            ASSERT_EQ(item.itemId, static_cast<ItemId>(500 + index));
            EXPECT_EQ(pParty->mm8ArtifactCollection.collected, acquired);
            const auto record = ore_test::nativeItem(item);
            if (index == 1)
                flag.set(false); // Already initialized history must observe a physical acquisition while disabled.
            pParty->setHoldingItem(item); // Actual production acquisition boundary, not a direct collected-bit fixture.
            acquired[index] = true;
            EXPECT_EQ(pParty->mm8ArtifactCollection.collected, acquired);
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), record);
            const Item lost = pParty->takeHoldingItem(); // Explicit loss fixture; loss cannot reopen a collected artifact.
            EXPECT_EQ(ore_test::nativeItem(lost), record);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(pParty->mm8ArtifactCollection.collected, acquired);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
            flag.set(true);
        }
        const auto collected = pParty->mm8ArtifactCollection;
        const auto exhaustedRandom = random->captureGameplayState();
        EXPECT_FALSE(unavailable.GenerateArtifact());
        EXPECT_EQ(ore_test::nativeItem(unavailable), seed);
        EXPECT_EQ(random->captureGameplayState(), exhaustedRandom);
        EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        flag.set(false);
        EXPECT_FALSE(unavailable.GenerateArtifact());
        EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    });
}

GAME_TEST(MM8ArtifactCollection, GenuineCoincidentPreviewsUseCollectedTakeFenceAndRerollExcludesFirstPhysicalAcquisition) {
    ArtifactCollectionFlag flag(true);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto actors = artifact_test::prepareCorpses(game);
    // Native reservations are deliberately exhausted; none is physically owned by this fixture hero.
    pParty->mm8GeneratedArtifacts.fill(true);
    mm8::initializeArtifactCollection(pParty);
    const auto collection = pParty->mm8ArtifactCollection;
    ASSERT_TRUE(collection.initialized);
    ASSERT_TRUE(std::ranges::none_of(collection.collected, [](bool value) { return value; }));
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto first = artifact_test::preview(game, actors[0], collection.collected);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const auto second = artifact_test::preview(game, actors[1], collection.collected);
    ASSERT_EQ(first.second.currentOffer, second.second.currentOffer);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, first, true));
    const auto gold = pParty->uNumGold;
    const int firstIndex = first.second.currentOffer.rawDword(MM8ItemDword::NUMBER) - 500;
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), first.second.currentOffer);
    auto collected = collection.collected;
    collected[firstIndex] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game, PlatformKey::KEY_DIGIT_1));
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, second, true));
    const auto items = ore_test::ownedItems(*pParty);
    auto *random = application->component<EngineRandomComponent>();
    const auto beforeRefusal = random->captureGameplayState();
    for (bool enabled : {false, true}) {
        flag.set(enabled); // Native reservation and collected history independently refuse this same pending item.
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        ASSERT_TRUE(monsterLootPopupOpen());
        EXPECT_EQ(pParty->mm8Fortune.offers.at(second.first), second.second);
        EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->uNumGold, gold);
        EXPECT_EQ(random->captureGameplayState(), beforeRefusal);
    }
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifact_test::artifactInput());
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    const auto rerolled = pParty->mm8Fortune.offers.at(second.first);
    const int next = rerolled.currentOffer.rawDword(MM8ItemDword::NUMBER);
    ASSERT_EQ(next, artifact_test::expectedArtifact(collected));
    EXPECT_NE(next - 500, firstIndex);
    EXPECT_EQ(random->captureGameplayState(), artifact_test::artifactEndpoint());
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), rerolled.currentOffer);
    collected[next - 500] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->uNumGold, gold);
    gameTimer->setPaused(false);
}
