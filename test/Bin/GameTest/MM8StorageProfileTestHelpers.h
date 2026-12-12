#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MM8ChestTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/MM8/MM8Storage.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "GUI/GUIButton.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

namespace storage_profile {

inline MM8ItemRecord opaqueItem() {
    // Explicit native raw-item fixture. Padding is an unknown byte, not a mod flag or a generated reward.
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, 54);
    result.setRawDword(MM8ItemDword::FLAGS, std::to_underlying(ITEM_IDENTIFIED));
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 17);
    result.setRawByte(MM8ItemByte::OWNER, 13);
    result.setRawByte(MM8ItemByte::PADDING, 0xB7);
    return result;
}

inline void open(EngineController &game) {
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    game.pressGuiButton("SessionMods_Storage");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM8_STORAGE);
}

inline void close(EngineController &game) {
    game.pressGuiButton("MM8Storage_Back");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void depositHeld(EngineController &game) {
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto item = ore_test::nativeItem(pParty->pPickedItem);
    auto expected = pParty->mm8Storage;
    expected.push_back(item);
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    ASSERT_NO_FATAL_FAILURE(open(game));
    ASSERT_EQ(ore_test::nativeItem(pParty->pPickedItem), item);
    game.pressGuiButton("MM8Storage_DepositHeld");
    game.tick(2);
    EXPECT_EQ(pParty->mm8Storage, expected);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    ASSERT_NO_FATAL_FAILURE(close(game));
}

inline void withdraw(EngineController &game, size_t index) {
    ASSERT_LT(index, pParty->mm8Storage.size());
    const auto item = pParty->mm8Storage[index];
    auto expected = pParty->mm8Storage;
    expected.erase(expected.begin() + index);
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto before = ore_test::ownedItems(*pParty);
    const auto roster = pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex());
    ASSERT_NO_FATAL_FAILURE(open(game));
    for (size_t page = 0; page < index / 8; ++page) {
        game.pressGuiButton("MM8Storage_StashNext");
        game.tick(2);
    }
    game.pressGuiButton(fmt::format("MM8Storage_WithdrawRow{}", index % 8));
    game.tick(2);
    EXPECT_EQ(pParty->mm8Storage, expected);
    const auto after = ore_test::ownedItems(*pParty);
    EXPECT_EQ(after.at(roster).size(), before.at(roster).size() + 1);
    EXPECT_EQ(std::ranges::count(after.at(roster), item), std::ranges::count(before.at(roster), item) + 1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    ASSERT_NO_FATAL_FAILURE(close(game));
}

inline void depositInventory(EngineController &game, const MM8ItemRecord &item) {
    std::vector<MM8ItemRecord> grid;
    for (InventoryConstEntry entry : pParty->activeCharacter().inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID)
            grid.push_back(ore_test::nativeItem(*entry.get()));
    const auto found = std::ranges::find(grid, item);
    ASSERT_NE(found, grid.end());
    const size_t index = found - grid.begin();
    auto expected = pParty->mm8Storage;
    expected.push_back(item);
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto before = ore_test::ownedItems(*pParty);
    const auto roster = pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex());
    ASSERT_NO_FATAL_FAILURE(open(game));
    for (size_t page = 0; page < index / 8; ++page) {
        game.pressGuiButton("MM8Storage_InventoryNext");
        game.tick(2);
    }
    game.pressGuiButton(fmt::format("MM8Storage_DepositRow{}", index % 8));
    game.tick(2);
    EXPECT_EQ(pParty->mm8Storage, expected);
    const auto after = ore_test::ownedItems(*pParty);
    EXPECT_EQ(after.at(roster).size() + 1, before.at(roster).size());
    EXPECT_EQ(std::ranges::count(after.at(roster), item) + 1, std::ranges::count(before.at(roster), item));
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    ASSERT_NO_FATAL_FAILURE(close(game));
}

inline std::array<bool, 43> ownedArtifacts(const Party &party) {
    std::array<bool, 43> result = {};
    const auto add = [&](int number) {
        if (number >= 500 && number <= 542)
            result[number - 500] = true;
    };
    for (const auto &inventory : ore_test::ownedItems(party))
        for (const auto &item : inventory)
            add(item.rawDword(MM8ItemDword::NUMBER));
    add(std::to_underlying(party.pPickedItem.itemId));
    for (const auto &item : party.mm8Storage)
        add(item.rawDword(MM8ItemDword::NUMBER));
    return result;
}

inline void expectState(const Party &party) {
    ASSERT_EQ(party.mm8Storage.size(), 2u);
    const int artifact = party.mm8Storage[0].rawDword(MM8ItemDword::NUMBER);
    ASSERT_GE(artifact, 500);
    ASSERT_LE(artifact, 542);
    EXPECT_EQ(party.mm8Storage[1], opaqueItem());
    ASSERT_TRUE(party.mm8ArtifactCollection.initialized);
    EXPECT_TRUE(party.mm8ArtifactCollection.collected[artifact - 500]);
    const auto owned = ownedArtifacts(party);
    bool generatedUncollected = false;
    int lost = -1;
    int lostCount = 0;
    for (int index = 0; index < 43; ++index) {
        generatedUncollected |= party.mm8GeneratedArtifacts[index] && !party.mm8ArtifactCollection.collected[index];
        if (owned[index])
            EXPECT_TRUE(party.mm8ArtifactCollection.collected[index]);
        if (party.mm8ArtifactCollection.collected[index] && !owned[index]) {
            lost = 500 + index;
            ++lostCount;
        }
    }
    EXPECT_EQ(lostCount, 1); // Exactly the declared acquired/lost artifact, in addition to adopted physical owners.
    EXPECT_TRUE(generatedUncollected); // New-game reservations are deliberately not interpreted as collection.
    ASSERT_GE(lost, 500);
    EXPECT_TRUE(party.mm8GeneratedArtifacts[lost - 500]);
    for (const auto &inventory : ore_test::ownedItems(party))
        EXPECT_EQ(std::ranges::count_if(inventory, [lost](const auto &item) {
            return item.rawDword(MM8ItemDword::NUMBER) == static_cast<uint32_t>(lost);
        }), 0); // Include every inactive retained body, not only the active party.
    EXPECT_EQ(party.pPickedItem.itemId, ITEM_NULL);
    const auto sources = artifact_test::sources(party);
    ASSERT_EQ(sources.size(), 1u);
    EXPECT_EQ(sources[0].second.currentOffer, party.mm8Storage[0]);
}

using FileReceipt = std::map<std::string, std::optional<std::string>>;

inline FileReceipt files(bool includeQuick) {
    FileReceipt result;
    for (const char *name : {"save000.mm8", "save000.mm8.bak", "quicksave0.mm8", "quicksave0.mm8.bak"}) {
        if (!includeQuick && std::string_view(name).starts_with("quick"))
            continue;
        const auto path = fmt::format("saves/{}", name);
        result[path] = ufs->exists(path) ? std::optional<std::string>(ufs->read(path).str()) : std::nullopt;
    }
    return result;
}

inline void expectFiles(const FileReceipt &before) {
    for (const auto &[path, bytes] : before) {
        EXPECT_EQ(ufs->exists(path), bytes.has_value()) << path;
        if (bytes)
            EXPECT_EQ(ufs->read(path).str(), *bytes) << path;
    }
}

inline std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    // Inspect the required feature declaration before asking the semantic staged decoder to consume the owner.
    MM8SaveEnvelope packet;
    deserialize(ufs->read(fmt::format("saves/{}", name)), &packet);
    const auto features = readMM8SessionSchema(packet.read(MM8_SESSION_SCHEMA_ENTRY), GameTitle::MM8);
    const Blob fork = packet.read(MM8_FORK_STATE_ENTRY);
    if (!features.requiresCollection || !features.requiresStorage ||
        fork.str().substr(0, 8) != std::string_view("EC8F\x03\0\0\0", 8))
        throw Exception("Storage continuation requires both declared capabilities and the version3 fork owner");
    auto result = fortune_test::saved(name);
    expectState(result->party());
    return result;
}

inline void refusePending(EngineController &game) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto sources = artifact_test::sources(*pParty);
    ASSERT_EQ(sources.size(), 1u);
    ASSERT_NO_FATAL_FAILURE(artifact_test::resume(game, sources[0], true));
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto items = ore_test::ownedItems(*pParty);
    const auto stash = pParty->mm8Storage;
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8Fortune.offers.at(sources[0].first), sources[0].second);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    ASSERT_NO_FATAL_FAILURE(artifact_test::closePreview(game));
}

inline void refusePriorGeneration() {
    const auto sources = artifact_test::sources(*pParty);
    ASSERT_EQ(sources.size(), 1u);
    EXPECT_NE(mm8::corpseFortuneKey(artifact_test::actorFor(sources[0])), sources[0].first);
    const auto before = fortune_test::forkOf(*pParty);
    const auto items = ore_test::ownedItems(*pParty);
    const auto generated = pParty->mm8GeneratedArtifacts;
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    // Specific negative API witness: refill removed the old corpse generation; there is no claimed UI entry now.
    EXPECT_FALSE(mm8::takeFortuneOffer(sources[0].first));
    EXPECT_EQ(fortune_test::forkOf(*pParty), before);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
}

inline void travelTo(EngineController &game, int event, MapId destination) {
    // The genuine corpse attacks leave recovery in the saved character. Let it expire normally before requiring
    // an acting recipient for a native face interaction. Do not clear recovery or force the selected owner.
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    standAtEventFace(game, event);
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    // An immediate native exit can finish its loading surface in the input frame. Require the actual destination
    // and settled input rather than waiting for a second loading screen that may never appear.
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("Storage trip to {} stayed on {} screen {} with selected {}",
        std::to_underlying(destination), std::to_underlying(engine->_currentLoadedMapId),
        std::to_underlying(current_screen_type), pParty->hasActiveCharacter());
}

inline void visitParkedMap(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const auto stash = pParty->mm8Storage;
    const auto collection = pParty->mm8ArtifactCollection;
    const auto sources = artifact_test::sources(*pParty);
    const auto respawns = pOutdoor->ddm.respawnCount;
    ASSERT_GT(pOutdoor->ddm.lastRespawnDay, 0); // Require a real timed refill rather than an initial-map reset.
    travelTo(game, 501, pMapTable->GetMapInfo("d05.blv")); // Authored face input, not a house visit.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    {
        // Declared refill eligibility fixture, not natural waiting. The actual exit and native loader perform refill.
        const auto island = pMapTable->GetMapInfo("out01.odm");
        ScopedRollback interval(&pMapTable->pInfos[island].respawnIntervalDays, 0u);
        travelTo(game, 501, island);
        ASSERT_EQ(engine->_currentLoadedMapId, island);
        ASSERT_EQ(pOutdoor->ddm.respawnCount, respawns + 1);
    }
    EXPECT_EQ(pParty->mm8Storage, stash);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
    EXPECT_EQ(artifact_test::sources(*pParty), sources);
}
} // namespace storage_profile
