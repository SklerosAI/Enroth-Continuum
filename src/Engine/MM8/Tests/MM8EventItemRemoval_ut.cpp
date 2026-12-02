#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8EventItemRemoval.h"
#include "Utility/Exception.h"

namespace {

constexpr ItemId wanted = static_cast<ItemId>(539);

void put(CharacterInventory &inventory, int index, Pointi position, Sizei size = Sizei(1, 1)) {
    ASSERT_TRUE(inventory.tryRestoreAt(index, position, Item(wanted), {wanted, size}));
}

} // namespace

UNIT_TEST(MM8EventItemRemoval, HeldMatchPrecedesSelectorsAndDoesNotNeedAnOccupiedBody) {
    const auto held = mm8::selectEventItemRemoval({}, wanted, wanted, 99);
    ASSERT_TRUE(held);
    EXPECT_EQ(held->kind, mm8::EventItemRemovalKind::HELD);
    EXPECT_EQ(held->recordIndex, -1);
    EXPECT_FALSE(mm8::selectEventItemRemoval({}, ITEM_NULL, wanted, -1));
    EXPECT_THROW(mm8::selectEventItemRemoval({}, ITEM_NULL, wanted, 0), Exception);
    EXPECT_THROW(mm8::selectEventItemRemoval({}, ITEM_NULL, ITEM_NULL, -1), Exception);
}

UNIT_TEST(MM8EventItemRemoval, ActiveFifthPrecedesOccupiedOrderAndExhaustionFallsBackWithoutRemovingAnythingElse) {
    std::array<CharacterInventory, 5> inventories;
    std::array<const CharacterInventory *, 5> selected;
    for (size_t slot = 0; slot < inventories.size(); ++slot) {
        put(inventories[slot], 10 + slot, Pointi(0, 0));
        selected[slot] = &inventories[slot];
    }
    const auto first = mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, 4);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->kind, mm8::EventItemRemovalKind::INVENTORY);
    EXPECT_EQ(first->occupiedSlot, 4u);
    EXPECT_EQ(first->recordIndex, 14);
    EXPECT_EQ(inventories[4].size(), 1u); // Selection has no mutation.
    (void)inventories[4].take(inventories[4].entry(first->recordIndex));
    const auto next = mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, 4);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->occupiedSlot, 0u);
    EXPECT_EQ(next->recordIndex, 10);
    EXPECT_THROW(mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, 5), Exception);
}

UNIT_TEST(MM8EventItemRemoval, GridRowOrderPrecedesPhysicalRecordAndEquipmentUsesNativeSlotOrder) {
    CharacterInventory inventory;
    put(inventory, 0, Pointi(10, 8));
    put(inventory, 119, Pointi(0, 1));
    put(inventory, 118, Pointi(13, 0));
    // Synthetic geometry isolates the selector from catalog/equipment eligibility, which is preflighted elsewhere.
    ASSERT_TRUE(inventory.tryRestoreAt(120, ITEM_SLOT_OFF_HAND, Item(wanted), {wanted, Sizei(1, 1)}));
    ASSERT_TRUE(inventory.tryRestoreAt(2, ITEM_SLOT_MAIN_HAND, Item(wanted), {wanted, Sizei(1, 1)}));
    const std::array<const CharacterInventory *, 1> selected = {&inventory};
    for (int expected : {118, 119, 0, 120, 2}) {
        const auto next = mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, 0);
        ASSERT_TRUE(next);
        EXPECT_EQ(next->recordIndex, expected);
        (void)inventory.take(inventory.entry(next->recordIndex));
    }
    EXPECT_FALSE(mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, 0));
}

UNIT_TEST(MM8EventItemRemoval, NoActiveScansOwnedAnchorsSafelyAndForeignTopologyRefuses) {
    std::array<CharacterInventory, 2> inventories;
    put(inventories[0], 17, Pointi(1, 0), Sizei(3, 2));
    put(inventories[1], 1, Pointi(0, 0));
    const std::array<const CharacterInventory *, 2> selected = {&inventories[0], &inventories[1]};
    const auto next = mm8::selectEventItemRemoval(selected, ITEM_NULL, wanted, -1);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->occupiedSlot, 0u);
    EXPECT_EQ(next->recordIndex, 17);
    auto foreign = CharacterInventory::forMM6();
    const std::array<const CharacterInventory *, 1> unsupported = {&foreign};
    EXPECT_THROW(mm8::selectEventItemRemoval(unsupported, ITEM_NULL, wanted, -1), Exception);
}
