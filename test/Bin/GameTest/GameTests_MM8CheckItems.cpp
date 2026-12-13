#include <array>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8EventSkillDoorTestHelpers.h"

#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace {
static Item physical(int id, int tag, bool broken = false) {
    Item result;
    mm8::setItemIdIntoNull(&result, static_cast<ItemId>(id), std::to_underlying(ITEM_IDENTIFIED));
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, tag);
    result.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
    if (broken)
        result.SetBroken();
    return result;
}

static void equip(size_t roster, int id, int tag, bool broken = false) {
    // Declared physical equipment/condition fixture, not acquiring, equipping or breaking an item through play.
    const auto item = physical(id, tag, broken);
    ASSERT_EQ(item.type(), ITEM_TYPE_ARMOUR);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(roster).inventory.tryEquip(ITEM_SLOT_ARMOUR, item,
        {item.itemId, pItemTable->itemSizes[item.itemId]}));
}

static void bag(size_t roster, int id, int tag) {
    ASSERT_TRUE(pParty->pCharacters.rosterAt(roster).inventory.tryAdd(physical(id, tag)));
}

static std::string countScript(int event, int first, int last, int count) {
    std::string payload;
    for (int value : {first, last, count}) {
        payload.push_back(static_cast<char>(value));
        payload.push_back(static_cast<char>(value >> 8));
    }
    payload.push_back(3); // Real compare jump, not a direct count-helper call.
    return event_fix_test::record(event, 0, EVENT_CheckItemsCount, payload) +
        event_fix_test::record(event, 1, EVENT_Set, event_fix_test::variable(125, 0)) +
        event_fix_test::record(event, 2, EVENT_Exit) +
        event_fix_test::record(event, 3, EVENT_Set, event_fix_test::variable(125, 1)) +
        event_fix_test::record(event, 4, EVENT_Exit);
}

static void query(EngineController &game, event_fix_test::Host host, int first, int last, int expected) {
    const auto owned = ore_test::ownedItems(*pParty);
    const auto held = ore_test::nativeItem(pParty->pPickedItem);
    const auto gold = pParty->GetGold();
    const auto selected = pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex());
    for (int threshold : {expected, expected + 1}) {
        SCOPED_TRACE(fmt::format("range={}..{} threshold={}", first, last, threshold));
        ASSERT_NO_FATAL_FAILURE(event_fix_test::bindEventScript(game, countScript(host.event, first, last, threshold)));
        engine->_persistentVariables.mapVars[0] = 77;
        const Pid target = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(),
            &vis_decoration_noevent_filter, &vis_door_filter).pid;
        ASSERT_EQ(target.type(), OBJECT_Face);
        ASSERT_EQ(pIndoor->faces[target.id()].eventId, host.event);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE); // Actual native-facing keyboard interaction also retains a held item.
        game.tick();
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], threshold == expected ? 1 : 0);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), held);
        EXPECT_EQ(pParty->GetGold(), gold);
        ASSERT_TRUE(pParty->hasActiveCharacter());
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), selected);
    }
}
} // namespace

GAME_TEST(MM8CheckItems, ActualCountEventIncludesBrokenEquipmentOnlyWithFixAndPreservesNativeRangeAndPhysicalOwners) {
    const bool previous = engine->config->gameplay.FixMM8CheckItemsCount.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8CheckItemsCount.setValue(previous));
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
    pack_test::setOrder(std::array<size_t, 5>{0, 7, 11, 28, 49}, 4);
    for (auto &body : pParty->pCharacters) {
        body.inventory.clear();
        body.conditions.resetAll();
        body.health = body.GetMaxHealth();
        body.timeToRecovery = 0_ticks;
    }
    ASSERT_NO_FATAL_FAILURE(equip(0, 84, 0xA0, true));
    ASSERT_NO_FATAL_FAILURE(equip(7, 84, 0xA1));
    ASSERT_NO_FATAL_FAILURE(equip(28, 85, 0xA2));
    ASSERT_NO_FATAL_FAILURE(bag(11, 85, 0xA3));
    ASSERT_NO_FATAL_FAILURE(bag(49, 84, 0xA4));
    pParty->pCharacters.rosterAt(8).inventory.clear();
    ASSERT_NO_FATAL_FAILURE(bag(8, 84, 0xA5)); // Inactive retained inventory never contributes.
    const auto host = event_fix_test::findHost(game); // Original supported d05 face, supplied mod-event payload.
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8CheckItemsCount.setValue(fixed);
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_NO_FATAL_FAILURE(query(game, host, 84, 85, fixed ? 4 : 3));
        ASSERT_NO_FATAL_FAILURE(query(game, host, 84, 84, fixed ? 3 : 2));
        ASSERT_NO_FATAL_FAILURE(query(game, host, 85, 85, 2)); // Equipment still matches the first ID only.
        pParty->setHoldingItem(physical(85, 0xA6)); // Declared cursor source, retained by actual keyboard interaction.
        ASSERT_NO_FATAL_FAILURE(query(game, host, 84, 85, fixed ? 5 : 4));
        ASSERT_NO_FATAL_FAILURE(query(game, host, 85, 85, 3));
        const Item removed = pParty->takeHoldingItem();
        EXPECT_EQ(removed.itemId, static_cast<ItemId>(85));
    }
}
