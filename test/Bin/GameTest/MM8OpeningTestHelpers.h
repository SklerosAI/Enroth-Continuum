#pragma once

#include <algorithm>
#include <functional>
#include <iterator>
#include <string>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "MM8JourneyTestHelpers.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ChestTable.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/MM8ChestLayout.h"

// Ordinary New Game observation, separate from the owner's free exploration. No alternate starting profile is used.
namespace opening_actions_test {

inline std::string record(const Item &item) {
    const auto native = captureMM8WorldItem(item, mm8::liveInventoryContext());
    return {reinterpret_cast<const char *>(native.bytes().data()), native.bytes().size()};
}

inline int partyCount(ItemId id) {
    int count = pParty->pPickedItem.itemId == id;
    for (const Character &member : pParty->pCharacters)
        count += std::ranges::distance(member.inventory.entries(id));
    return count;
}

inline void lootNearbyOpeningChest(EngineController &game, const std::function<void()> &capture = {}) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_GT(vChests.size(), 13u);
    ASSERT_FALSE(vChests[13].Trapped()); // Native out01 chest13 flags4: opened marker, not trapped bit1.
    const int deaths = pParty->uNumDeaths;
    journey_test::walkTo(game, Vec2f(3420, 7616), 55); // Native start is3560,7696: short adjacent market approach.
    journey_test::facePoint(game, Vec2f(3200, 7616));
    journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    journey_test::tap(game, PlatformKey::KEY_SPACE);
    if (current_screen_type == SCREEN_GAME) {
        game.pointMouseAtFace(1706); // Real visible east side bound to authored event94, never runEvent.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_NE(pGUIWindow_CurrentChest, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentChest->chestId(), 13);
    if (capture)
        capture();
    auto entries = vChests[13].inventory.entries();
    const auto found = std::ranges::find_if(entries, [](auto entry) {
        return entry.zone() == INVENTORY_ZONE_GRID && !entry->isGold();
    });
    ASSERT_NE(found, entries.end());
    const auto entry = *found;
    const ItemId id = entry->itemId;
    const Pointi cell = entry.geometry().topLeft();
    const std::string bytes = record(*entry);
    const int chestBefore = std::ranges::distance(vChests[13].inventory.entries(id));
    const int partyBefore = partyCount(id);
    const int totalBefore = chestBefore + partyBefore;
    game.pressAndReleaseButton(BUTTON_LEFT,
        mm8ChestScreenPoint(chestTable[vChests[13].chestTypeId].inventoryOffset + cell * 32 + Pointi(16, 16)));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    EXPECT_EQ(record(pParty->pPickedItem), bytes);
    EXPECT_EQ(std::ranges::distance(vChests[13].inventory.entries(id)), chestBefore - 1);
    EXPECT_EQ(partyCount(id), partyBefore + 1); // Includes actual cursor owner at this boundary.
    journey_test::tap(game, PlatformKey::KEY_DIGIT_1); // Ordinary portrait hotkey puts held item in hero pack.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(partyCount(id), partyBefore + 1);
    EXPECT_EQ(std::ranges::distance(vChests[13].inventory.entries(id)) + partyCount(id), totalBefore);
    EXPECT_TRUE(std::ranges::any_of(pParty->pCharacters[0].inventory.entries(), [&](auto owned) {
        return record(*owned) == bytes;
    }));
    journey_test::closeToGame(game);
    EXPECT_EQ(pParty->uNumDeaths, deaths);
}

} // namespace opening_actions_test

