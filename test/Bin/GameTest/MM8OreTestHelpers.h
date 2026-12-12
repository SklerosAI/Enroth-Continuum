#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/UI/UIMonsterLoot.h"

namespace ore_test {

struct Provider {
    const char *map;
    int npc;
    int house;
    int event;
};

// Native house/NPC/topic bindings, independently checked in the owned tables and map scripts.
inline constexpr std::array<Provider, 6> providers = {{
    {"out03.odm", 411, 326, 594}, {"out03.odm", 412, 314, 595}, {"out03.odm", 413, 315, 596},
    {"out06.odm", 414, 361, 594}, {"out06.odm", 415, 375, 595}, {"out06.odm", 416, 378, 596},
}};

inline GUIWindow_MonsterLoot *popup() {
    for (GUIWindow *window : lWindowList)
        if (auto *result = dynamic_cast<GUIWindow_MonsterLoot *>(window))
            return result;
    return nullptr;
}

inline MM8ItemRecord nativeItem(const Item &item) {
    return item.mm8RawRecord ? captureMM8WorldItem(item, mm8::liveInventoryContext()) : captureMM8DefaultNullItem(item);
}

// Physical retained-record order keeps ownership assertions independent of the current active-slot order.
inline std::vector<std::vector<MM8ItemRecord>> ownedItems(const Party &party) {
    std::vector<std::vector<MM8ItemRecord>> result(party.pCharacters.rosterSize());
    for (size_t roster = 0; roster < party.pCharacters.rosterSize(); ++roster)
        for (const auto entry : party.pCharacters.rosterAt(roster).inventory.entries())
            result[roster].push_back(nativeItem(*entry));
    return result;
}

inline int countItem(const Party &party, ItemId id) {
    int result = party.pPickedItem.itemId == id;
    for (const Character &body : party.pCharacters)
        result += std::ranges::count_if(body.inventory.entries(), [id](const auto entry) { return entry->itemId == id; });
    return result;
}

inline std::pair<std::string, mm8::FortuneOffer> pendingPaid() {
    for (const auto &[key, offer] : pParty->mm8Fortune.offers)
        if (offer.kind == mm8::FortuneSource::PaidService && !offer.consumed)
            return {key, offer};
    throw Exception("Native ore input did not publish a pending paid receipt");
}

inline void enter(EngineController &game, const Provider &provider = providers[0]) {
    pack_test::enterOutdoorHouse(game, provider.map, static_cast<HouseId>(provider.house));
    auto *npc = &pNPCStats->pNPCData.at(provider.npc);
    ASSERT_EQ(npc->house, static_cast<HouseId>(provider.house));
    ASSERT_EQ(npc->dialogue_1_evt_id, provider.event);
    const auto resident = std::ranges::find(houseNpcs, npc, &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, npc);
    const auto context = makeMM8NpcTopicContext(*npc, 0);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->source, EVT_SOURCE_GLOBAL);
    EXPECT_EQ(context->eventId, provider.event);
    EXPECT_EQ(context->objectPid.packed(), 0);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, provider.npc);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, provider.house);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, 0);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, std::to_underlying(engine->_currentLoadedMapId));
}

inline void request(EngineController &game) {
    pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1);
}

inline void supplyHeldOre(EngineController &game, int nativeItem) {
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.runGameRoutine([&] {
        Item ore;
        mm8::setItemIdIntoNull(&ore, static_cast<ItemId>(nativeItem));
        pParty->setHoldingItem(ore); // Declared acquisition fixture, never a native reward/receipt replacement.
    });
}

inline void supplyBagOre(EngineController &game, size_t slot, int nativeItem) {
    game.runGameRoutine([&] {
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[slot].inventory, static_cast<ItemId>(nativeItem)));
    });
}

inline void prepareStorage(EngineController &game) {
    game.runGameRoutine([] {
        // Explicit occupied-native-body and empty-bag fixture. This is not recruitment/acquisition evidence.
        for (size_t roster : {size_t(0), size_t(7)})
            pParty->pCharacters.rosterAt(roster).inventory.clear();
        constexpr std::array<size_t, 2> order = {0, 7};
        pack_test::setOrder(order, 0);
    });
}

inline void stashHeld(EngineController &game, PlatformKey key = PlatformKey::KEY_DIGIT_1) {
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    if (monsterLootPopupOpen()) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    // Portrait input stores the exact held owner before leaving the house can auto-stow it.
    game.pressAndReleaseKey(key);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.goToGame();
}

inline void expectTypedOffer(const std::array<bool, 43> &generatedBefore) {
    ASSERT_NE(popup(), nullptr);
    const auto &offer = pParty->mm8Fortune.offers.at(popup()->mm8ReceiptKey());
    ASSERT_EQ(offer.kind, mm8::FortuneSource::PaidService);
    ASSERT_GE(offer.itemType, 20);
    ASSERT_LE(offer.itemType, 22);
    const auto id = offer.currentOffer.rawDword(MM8ItemDword::NUMBER);
    EXPECT_GE(id, 1u);
    EXPECT_LE(id, 499u); // Native typed ore never enters the ANY-only artifact branch.
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generatedBefore);
}

} // namespace ore_test
