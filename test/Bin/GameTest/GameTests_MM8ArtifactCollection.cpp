#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8StorageProfileTestHelpers.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIHouses.h"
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

struct StorageLaunchFlag {
    std::optional<std::string> previous;
    StorageLaunchFlag() {
        if (const char *value = std::getenv("ENROTH_MM8_STORAGE"))
            previous = value;
        ::setenv("ENROTH_MM8_STORAGE", "1", 1);
    }
    ~StorageLaunchFlag() {
        if (previous)
            ::setenv("ENROTH_MM8_STORAGE", previous->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_STORAGE");
    }
};

ItemId lastStoredItem() {
    return pParty->mm8Storage.empty() ? ITEM_NULL : static_cast<ItemId>(pParty->mm8Storage.back().rawDword(MM8ItemDword::NUMBER));
}

ItemId offeredItem(const artifact_test::Source &source) {
    return static_cast<ItemId>(source.second.currentOffer.rawDword(MM8ItemDword::NUMBER));
}

void sellOnTheIsland(EngineController &game, ItemId item) {
    // Sells the item from the first member's pack at the Dagger Wound weapon, armor or magic shop that buys it, and
    // leaves the shop.
    const ItemType type = pItemTable->items[item].type;
    const int house = isWeapon(type) ? 1 : isArmor(type) ? 15 : 29;
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(house));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const InventoryEntry entry = pParty->pCharacters[0].inventory.find(item);
    ASSERT_TRUE(entry);
    const Pointi cell = entry.geometry().topLeft();
    const Pointi point(6 + cell.x * 32 + 16, 32 + cell.y * 32 + 16);
    game.moveMouse(point);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    game.goToGame();
}
} // namespace

GAME_TEST(MM8ArtifactCollection, NativeExhaustionReopensOnlyLostUncollectedArtifactsAndPhysicalAcquisitionSurvivesLossAndDisable) {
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
        EXPECT_FALSE(repeated.GenerateArtifact()); // The generated copy still exists, so no second one rolls.
        EXPECT_EQ(repeated.itemId, ITEM_NULL);
        EXPECT_EQ(random->captureGameplayState(), firstAvailable);
        EXPECT_EQ(pParty->mm8ArtifactCollection, beforeAcquisition); // Generation never records collection.

        std::array<bool, 43> acquired = {};
        for (int index = 0; index < 43; ++index) {
            pParty->mm8GeneratedArtifacts[index] = false; // Declared loss fixture: the generated copy is gone.
            random->restoreGameplayState(firstAvailable);
            Item item;
            const ItemId candidate = static_cast<ItemId>(500 + index);
            if (index == 10 || index == 12 || index == 32) {
                EXPECT_FALSE(item.GenerateArtifact());
                EXPECT_EQ(random->captureGameplayState(), firstAvailable);
                pParty->mm8GeneratedArtifacts[index] = true;
                mm8::setItemIdIntoNull(&item, candidate); // The map carrier supplies the fixed item.
            } else {
                ASSERT_TRUE(item.GenerateArtifact());
            }
            ASSERT_EQ(item.itemId, candidate);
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
    pParty->mm8GeneratedArtifacts.fill(false); // Declared fixture: no native reservation, and this hero owns no artifact.
    mm8::initializeArtifactCollection(pParty);
    const auto collection = pParty->mm8ArtifactCollection;
    ASSERT_TRUE(collection.initialized);
    ASSERT_TRUE(std::ranges::none_of(collection.collected, [](bool value) { return value; }));
    auto generated = pParty->mm8GeneratedArtifacts;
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
    generated[firstIndex] = true;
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
    generated[next - 500] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection.collected, collected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->uNumGold, gold);
    gameTimer->setPaused(false);
}

GAME_TEST(MM8ArtifactCollection, StoredFortuneArtifactKeepsItsCoincidentPreviewRefusedByTheNativeReservation) {
    // With All Artifacts off, a Fortune artifact moved into Storage should keep its native reservation, so a second
    // preview of the same artifact refuses Take and rerolls to another artifact.
    ArtifactCollectionFlag flag(false);
    StorageLaunchFlag storage;
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto actors = artifact_test::prepareCorpses(game);
    const auto first = artifact_test::preview(game, actors[0]);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const auto second = artifact_test::preview(game, actors[1]);
    ASSERT_EQ(second.second.currentOffer, first.second.currentOffer);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const ItemId artifact = offeredItem(first);
    auto reserved = pParty->mm8GeneratedArtifacts;
    reserved[std::to_underlying(artifact) - 500] = true;
    const auto next = static_cast<ItemId>(artifact_test::expectedArtifact(reserved));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto stored = tapes.custom([] { return lastStoredItem(); });
    auto reservations = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8GeneratedArtifacts, true)); });
    auto status = tapes.statusBar();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, first, true));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, second, true));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifact_test::artifactInput()); // The same controlled native draws as both previews.
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    EXPECT_EQ(held, tape(ITEM_NULL, artifact, ITEM_NULL, next, ITEM_NULL));
    EXPECT_EQ(stored, tape(ITEM_NULL, artifact, next));
    EXPECT_EQ(reservations.adjacentDeltas(), tape(1, 1));
    EXPECT_CONTAINS(status, "This artifact has already been generated. Reroll this reward.");
    gameTimer->setPaused(false);
}

GAME_TEST(MM8ArtifactCollection, StoredFortuneArtifactKeepsItsCoincidentPreviewRefusedByCollectedHistory) {
    // With All Artifacts on, a Fortune artifact moved into Storage should stay collected, so a second preview of the
    // same artifact refuses Take and rerolls to an uncollected artifact.
    ArtifactCollectionFlag flag(true);
    StorageLaunchFlag storage;
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto actors = artifact_test::prepareCorpses(game);
    pParty->mm8GeneratedArtifacts.fill(false); // Declared fixture: no native reservation, and this hero owns no artifact.
    mm8::initializeArtifactCollection(pParty);
    const auto uncollected = pParty->mm8ArtifactCollection.collected;
    const auto first = artifact_test::preview(game, actors[0], uncollected);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const auto second = artifact_test::preview(game, actors[1], uncollected);
    ASSERT_EQ(second.second.currentOffer, first.second.currentOffer);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
    const ItemId artifact = offeredItem(first);
    auto collected = uncollected;
    collected[std::to_underlying(artifact) - 500] = true;
    const auto next = static_cast<ItemId>(artifact_test::expectedArtifact(collected));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto stored = tapes.custom([] { return lastStoredItem(); });
    auto history = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8ArtifactCollection.collected, true)); });
    auto reservations = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8GeneratedArtifacts, true)); });
    auto status = tapes.statusBar();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, first, true));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, second, true));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifact_test::artifactInput()); // The same controlled native draws as both previews.
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    EXPECT_EQ(held, tape(ITEM_NULL, artifact, ITEM_NULL, next, ITEM_NULL));
    EXPECT_EQ(stored, tape(ITEM_NULL, artifact, next));
    EXPECT_EQ(history.adjacentDeltas(), tape(1, 1));
    EXPECT_EQ(reservations.adjacentDeltas(), tape(1, 1));
    EXPECT_CONTAINS(status, "This artifact has already been collected. Reroll this reward.");
    gameTimer->setPaused(false);
}

GAME_TEST(MM8ArtifactCollection, ArtifactSoldToAShopIsNotOfferedByTheNextCorpse) {
    // An artifact taken from a corpse and sold to a shop is gone, but it stays generated, and collected with All
    // Artifacts on. The next corpse's same artifact roll should offer another artifact.
    for (bool collection : {false, true}) {
        SCOPED_TRACE(collection);
        test.prepareForNextTest();
        ArtifactCollectionFlag flag(collection);
        ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
        const auto actors = artifact_test::prepareCorpses(game);
        const auto unavailable = collection ? storage_profile::ownedArtifacts(*pParty) : pParty->mm8GeneratedArtifacts;
        const ItemId artifact = static_cast<ItemId>(artifact_test::expectedArtifact(unavailable));
        auto sold = unavailable;
        sold[std::to_underlying(artifact) - 500] = true;
        const ItemId next = static_cast<ItemId>(artifact_test::expectedArtifact(sold));
        auto shown = tapes.custom([] {
            GUIWindow_MonsterLoot *popup = ore_test::popup();
            return popup ? std::optional(popup->offer().item.itemId) : std::nullopt;
        });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto owned = tapes.custom([artifact] { return ore_test::countItem(*pParty, artifact); });
        auto gold = tapes.gold();
        auto reserved = tapes.custom([artifact] { return pParty->mm8GeneratedArtifacts[std::to_underlying(artifact) - 500]; });
        auto collected = tapes.custom([artifact] { return pParty->mm8ArtifactCollection.collected[std::to_underlying(artifact) - 500]; });
        test.startTaping();
        artifact_test::preview(game, actors[0], unavailable);
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
        gameTimer->setPaused(false); // End the transaction-only pause of the preview fixture.
        ASSERT_NO_FATAL_FAILURE(sellOnTheIsland(game, artifact));
        artifact_test::preview(game, actors[1], sold);
        ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
        test.stopTaping();
        EXPECT_EQ(shown, tape<std::optional<ItemId>>(std::nullopt, artifact, std::nullopt, next, std::nullopt));
        EXPECT_EQ(held, tape(ITEM_NULL, artifact, ITEM_NULL));
        EXPECT_EQ(owned, tape(0, 1, 0));
        ASSERT_EQ(gold.size(), 2);
        EXPECT_GT(gold[1], gold[0]);
        EXPECT_EQ(reserved, tape(false, true));
        EXPECT_EQ(collected, collection ? tape(false, true) : tape(false));
    }
}
