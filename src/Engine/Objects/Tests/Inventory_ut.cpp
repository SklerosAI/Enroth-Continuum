#include <array>
#include <climits>
#include <memory>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Objects/Inventory.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"

GAME_TEST(Inventory, Initialization) {
    // Sanity checks for Inventory construction.
    Inventory inventory(Sizei(5, 5), 50);
    EXPECT_EQ(inventory.gridSize(), Sizei(5, 5));
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_EQ(inventory.capacity(), 50);
}

GAME_TEST(Inventory, RestoreUnplacedOwnerRefusesOccupiedAndOutOfRangeSlots) {
    ChestInventory inventory(Sizei(9, 9));
    Item marker;
    marker.itemId = static_cast<ItemId>(-3);
    ASSERT_TRUE(inventory.tryRestoreStashAt(17, marker));
    EXPECT_EQ(inventory.entry(17)->itemId, marker.itemId);
    EXPECT_EQ(inventory.entry(17).zone(), INVENTORY_ZONE_STASH);
    EXPECT_FALSE(inventory.tryRestoreStashAt(17, marker));
    EXPECT_FALSE(inventory.tryRestoreStashAt(-1, marker));
    EXPECT_FALSE(inventory.tryRestoreStashAt(140, marker));
    EXPECT_FALSE(inventory.tryRestoreStashAt(18, Item()));
    EXPECT_EQ(inventory.size(), 1);
}

GAME_TEST(Inventory, Storage) {
    // Checking that adding an item to grid works and provides expected results.
    Inventory inventory(Sizei(5, 5), Inventory::MAX_ITEMS);

    Item sword;
    sword.itemId = ITEM_CRUDE_LONGSWORD;
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), sword));

    InventoryEntry storedSword = inventory.add(Pointi(0, 0), sword);
    ASSERT_TRUE(storedSword);
    EXPECT_EQ(storedSword->itemId, ITEM_CRUDE_LONGSWORD);
    EXPECT_EQ(storedSword.zone(), INVENTORY_ZONE_GRID);
    EXPECT_EQ(storedSword.slot(), ITEM_SLOT_INVALID);
    EXPECT_EQ(storedSword.geometry(), Recti(Pointi(0, 0), sword.inventorySize()));
    EXPECT_EQ(inventory.size(), 1);
}

GAME_TEST(Inventory, StorageCells) {
    // Checking that items properly occupy grid cells.
    Inventory inventory(Sizei(9, 9), Inventory::MAX_ITEMS);

    Item helm;
    helm.itemId = ITEM_FULL_HELM; // Size = 2x2.
    inventory.add(Pointi(2, 2), helm);

    for (int x = 0; x < 9; x++) {
        for (int y = 0; y < 9; y++) {
            Pointi pos(x, y);
            EXPECT_EQ(inventory.canAdd(pos, Sizei(1, 1)), !Recti(Pointi(2, 2), Sizei(2, 2)).contains(pos));
        }
    }
}

GAME_TEST(Inventory, CrazyBigItem) {
    // Checking that we can add an item with size == inventory size.
    Inventory inventory(Sizei(2, 2), Inventory::MAX_ITEMS);

    Item helm;
    helm.itemId = ITEM_FULL_HELM; // Size = 2x2, fills whole inventory.
    inventory.add(Pointi(0, 0), helm);

    for (int x = 0; x < 2; x++) {
        for (int y = 0; y < 2; y++) {
            EXPECT_EQ(inventory.canAdd(Pointi(x, y), Sizei(1, 1)), false);
        }
    }
}

GAME_TEST(Inventory, StorageFull) {
    // Checking that we can't add items to an inventory that's full.
    Inventory inventory(Sizei(1, 1), 1);

    Item ring;
    ring.itemId = ITEM_BRASS_RING;

    InventoryEntry storedRing = inventory.add(Pointi(0, 0), ring);
    EXPECT_EQ(storedRing->itemId, ITEM_BRASS_RING);

    EXPECT_FALSE(inventory.canAdd(Pointi(0, 0), Sizei(1, 1)));
    EXPECT_FALSE(inventory.findSpace(Sizei(1, 1)));
    EXPECT_EQ(inventory.size(), inventory.capacity());
    EXPECT_FALSE(inventory.canEquip(ITEM_SLOT_RING1));
    EXPECT_FALSE(inventory.canStash());
}

GAME_TEST(Inventory, Equipment) {
    // Checking that equipping items works and provides expected results.
    Inventory inventory(Sizei(5, 5), Inventory::MAX_ITEMS);
    Item ring;
    ring.itemId = ITEM_BRASS_RING;

    EXPECT_TRUE(inventory.canEquip(ITEM_SLOT_RING1));
    InventoryEntry equippedRing = inventory.equip(ITEM_SLOT_RING1, ring);
    ASSERT_TRUE(equippedRing);
    EXPECT_EQ(equippedRing->itemId, ITEM_BRASS_RING);
    EXPECT_EQ(equippedRing.zone(), INVENTORY_ZONE_EQUIPMENT);
    EXPECT_EQ(equippedRing.slot(), ITEM_SLOT_RING1);
    EXPECT_TRUE(equippedRing.geometry().isEmpty());
    EXPECT_EQ(inventory.size(), 1);
}

GAME_TEST(Inventory, Stashing) {
    // Checking that stashing items works and provides expected results.
    Inventory inventory(Sizei(5, 5), Inventory::MAX_ITEMS);
    Item ring;
    ring.itemId = ITEM_BRASS_RING;

    EXPECT_TRUE(inventory.canStash());
    InventoryEntry buriedRing = inventory.stash(ring);
    ASSERT_TRUE(buriedRing);
    EXPECT_EQ(buriedRing->itemId, ITEM_BRASS_RING);
    EXPECT_EQ(buriedRing.zone(), INVENTORY_ZONE_STASH);
    EXPECT_EQ(buriedRing.slot(), ITEM_SLOT_INVALID);
    EXPECT_TRUE(buriedRing.geometry().isEmpty());
    EXPECT_EQ(inventory.size(), 1);
}

GAME_TEST(Inventory, TakeItem) {
    // Checking that taking an item from inventory works.
    Inventory inventory(Sizei(5, 5), Inventory::MAX_ITEMS);
    Item sword;
    sword.itemId = ITEM_CRUDE_LONGSWORD;

    InventoryEntry equippedSword = inventory.equip(ITEM_SLOT_MAIN_HAND, sword);
    Item returnedSword = inventory.take(equippedSword);
    EXPECT_EQ(returnedSword.itemId, ITEM_CRUDE_LONGSWORD);
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_FALSE(inventory.entry(ITEM_SLOT_MAIN_HAND));
}

GAME_TEST(Inventory, AddOrder) {
    // MM7 adds items to inventory by columns, so we check that our code does the same.
    Inventory inventory(Sizei(5, 5), Inventory::MAX_ITEMS);

    InventoryEntry ring0 = inventory.add(Item(ITEM_BRASS_RING));
    InventoryEntry ring1 = inventory.add(Item(ITEM_ANGELS_RING));
    InventoryEntry dagger = inventory.add(Item(ITEM_DAGGER));
    InventoryEntry sword = inventory.add(Item(ITEM_CRUDE_LONGSWORD));

    EXPECT_EQ(ring0.geometry(), Recti(0, 0, 1, 1));
    EXPECT_EQ(ring1.geometry(), Recti(0, 1, 1, 1));
    EXPECT_EQ(dagger.geometry(), Recti(0, 2, 1, 3));
    EXPECT_EQ(sword.geometry(), Recti(1, 0, 1, 5));
}

GAME_TEST(Inventory, EntryInvalidation) {
    // Checking that taking out an item from under an `InventoryEntry` invalidates the entry.
    Inventory inventory;
    InventoryEntry entry = inventory.add(Pointi(0, 0), Item(ITEM_BRASS_RING));

    Item item = inventory.take(entry);
    EXPECT_EQ(item.itemId, ITEM_BRASS_RING);

    EXPECT_FALSE(entry);
    EXPECT_EQ(entry.geometry(), Recti());
    EXPECT_EQ(entry.slot(), ITEM_SLOT_INVALID);
    EXPECT_EQ(entry.zone(), INVENTORY_ZONE_INVALID);
}

class ScopedInventoryItemTable {
 public:
    explicit ScopedInventoryItemTable(ItemTable *table) : _previous(std::exchange(pItemTable, table)) {}
    ~ScopedInventoryItemTable() { pItemTable = _previous; }

 private:
    ItemTable *_previous;
};

static Item rawBackedItem(ItemId id) {
    Item result(id);
    result.maxCharges = 8;
    result.mm8RawRecord.emplace();
    result.mm8RawRecord->setRawDword(MM8ItemDword::NUMBER, std::to_underlying(id));
    result.mm8RawRecord->setRawDword(MM8ItemDword::FLAGS, 0xf1234567);
    result.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xad);
    return result;
}
GAME_TEST(Inventory, ExplicitRestoreUsesNativeOnlyIdAndNullTable) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({4, 4}, 5);
    const Item item(static_cast<ItemId>(802));
    const InventoryItemGeometry geometry{item.itemId, {2, 2}};
    InventoryEntry restored = inventory.tryRestoreAt(4, Pointi(2, 2), item, geometry);
    ASSERT_TRUE(restored);
    EXPECT_EQ(restored.index(), 4);
    EXPECT_EQ(restored.geometry(), Recti(2, 2, 2, 2));
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            EXPECT_EQ(!!inventory.entry(Pointi(x, y)), x >= 2 && y >= 2);
    EXPECT_EQ(inventory.take(restored).itemId, item.itemId);
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_FALSE(inventory.entry(4));
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), Sizei(4, 4)));
}

GAME_TEST(Inventory, ExplicitInsertionIgnoresMismatchedGlobalTable) {
    auto alternate = std::make_unique<ItemTable>();
    alternate->itemSizes.fill({4, 4});
    ScopedInventoryItemTable table(alternate.get());
    Inventory inventory({4, 4}, 5);
    const Item item(ITEM_BRASS_RING);
    const InventoryItemGeometry geometry{item.itemId, {1, 2}};
    InventoryEntry restored = inventory.tryRestoreAt(3, Pointi(2, 0), item, geometry);
    ASSERT_TRUE(restored);
    InventoryEntry neighbor = inventory.tryAdd(Pointi(3, 0), Item(static_cast<ItemId>(802)), {static_cast<ItemId>(802), {1, 1}});
    ASSERT_TRUE(neighbor);
    EXPECT_EQ(restored.geometry(), Recti(2, 0, 1, 2));
    pItemTable = nullptr;
    EXPECT_EQ(restored.geometry(), Recti(2, 0, 1, 2));
    EXPECT_EQ(inventory.take(restored).itemId, item.itemId);
    EXPECT_TRUE(inventory.entry(Pointi(3, 0)));
    EXPECT_FALSE(inventory.entry(Pointi(2, 0)));
    EXPECT_FALSE(inventory.entry(Pointi(2, 1)));
    EXPECT_EQ(inventory.size(), 1);
}

GAME_TEST(Inventory, ExplicitGeometryRejectsMalformedBindingsBoundsAndOccupiedRecords) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({4, 4}, 5);
    const Item item(static_cast<ItemId>(802));
    const InventoryItemGeometry valid{item.itemId, {2, 2}};
    const std::array invalidBindings = {
        InventoryItemGeometry{ITEM_NULL, {1, 1}}, InventoryItemGeometry{ITEM_BRASS_RING, {1, 1}},
        InventoryItemGeometry{item.itemId, {0, 1}}, InventoryItemGeometry{item.itemId, {1, 0}},
        InventoryItemGeometry{item.itemId, {-1, 1}}, InventoryItemGeometry{item.itemId, {1, -1}}};
    for (const auto &binding : invalidBindings) {
        EXPECT_FALSE(inventory.tryRestoreAt(1, Pointi(0, 0), item, binding));
        EXPECT_FALSE(inventory.tryRestoreAt(1, ITEM_SLOT_MAIN_HAND, item, binding));
        EXPECT_FALSE(inventory.tryAdd(Pointi(0, 0), item, binding));
        EXPECT_FALSE(inventory.tryAdd(item, binding));
        EXPECT_FALSE(inventory.tryEquip(ITEM_SLOT_MAIN_HAND, item, binding));
    }
    EXPECT_FALSE(inventory.tryAdd(Pointi(0, 0), Item(), {ITEM_NULL, {1, 1}}));
    EXPECT_FALSE(inventory.tryAdd(Pointi(0, 0), Item(static_cast<ItemId>(-1)), {static_cast<ItemId>(-1), {1, 1}}));
    for (Sizei size : {Sizei(5, 1), Sizei(1, 5), Sizei(INT_MAX, INT_MAX)}) {
        EXPECT_FALSE(inventory.tryRestoreAt(1, Pointi(0, 0), item, {item.itemId, size}));
        EXPECT_FALSE(inventory.tryAdd(item, {item.itemId, size}));
    }
    for (Pointi position : {Pointi(-1, 0), Pointi(0, -1), Pointi(3, 3), Pointi(INT_MAX, 0), Pointi(0, INT_MAX)})
        EXPECT_FALSE(inventory.tryRestoreAt(1, position, item, valid));
    for (int index : {-1, 5, INT_MAX}) {
        EXPECT_FALSE(inventory.tryRestoreAt(index, Pointi(0, 0), item, valid));
        EXPECT_FALSE(inventory.tryRestoreAt(index, ITEM_SLOT_MAIN_HAND, item, valid));
    }
    for (ItemSlot slot : {ITEM_SLOT_INVALID, static_cast<ItemSlot>(std::to_underlying(ITEM_SLOT_LAST_VALID) + 1), static_cast<ItemSlot>(INT_MAX)}) {
        EXPECT_FALSE(inventory.tryRestoreAt(1, slot, item, valid));
        EXPECT_FALSE(inventory.tryEquip(slot, item, valid));
    }
    ASSERT_TRUE(inventory.tryRestoreAt(2, Pointi(0, 0), item, valid));
    EXPECT_FALSE(inventory.tryRestoreAt(2, Pointi(2, 2), item, valid));
    EXPECT_FALSE(inventory.tryRestoreAt(3, Pointi(1, 1), item, valid));
    EXPECT_FALSE(inventory.tryRestoreAt(2, ITEM_SLOT_MAIN_HAND, item, valid));
    EXPECT_EQ(inventory.size(), 1);
    EXPECT_EQ(inventory.entry(2).geometry(), Recti(0, 0, 2, 2));
}

GAME_TEST(Inventory, ExplicitNativeIdsPreserveIndexesAndRespectCapacity) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({4, 4}, 2);
    const Item first(static_cast<ItemId>(800));
    const Item second(static_cast<ItemId>(801));
    const Item third(static_cast<ItemId>(802));
    const InventoryItemGeometry firstGeometry{first.itemId, {1, 2}};
    ASSERT_TRUE(inventory.tryRestoreAt(1, Pointi(0, 0), first, firstGeometry));
    InventoryEntry equipped = inventory.tryRestoreAt(0, ITEM_SLOT_MAIN_HAND, second, {second.itemId, {2, 2}});
    ASSERT_TRUE(equipped);
    EXPECT_EQ(equipped.index(), 0);
    EXPECT_TRUE(equipped.geometry().isEmpty());
    EXPECT_FALSE(inventory.tryAdd(Pointi(2, 2), third, {third.itemId, {1, 1}}));
    EXPECT_FALSE(inventory.tryEquip(ITEM_SLOT_RING1, third, {third.itemId, {1, 1}}));
    EXPECT_EQ(inventory.take(inventory.entry(1)).itemId, first.itemId);
    InventoryEntry added = inventory.tryAdd(third, {third.itemId, {1, 1}});
    ASSERT_TRUE(added);
    EXPECT_EQ(added.index(), 1);
    EXPECT_EQ(added.geometry(), Recti(0, 0, 1, 1));
    EXPECT_EQ(inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, second.itemId);
    EXPECT_EQ(inventory.size(), 2);
}

GAME_TEST(Inventory, LegacyRestoreKeepsIdLimitsAndTableFreeEquipment) {
    auto alternate = std::make_unique<ItemTable>();
    alternate->itemSizes.fill({1, 1});
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({3, 3}, 3);
    const Item legacy(ITEM_BRASS_RING);
    const Item native(static_cast<ItemId>(802));
    EXPECT_FALSE(inventory.tryRestoreAt(0, Pointi(0, 0), legacy));
    EXPECT_FALSE(inventory.tryRestoreAt(0, Pointi(0, 0), native));
    EXPECT_FALSE(inventory.tryRestoreAt(0, ITEM_SLOT_MAIN_HAND, native));
    EXPECT_FALSE(inventory.tryRestoreAt(0, ITEM_SLOT_MAIN_HAND, Item()));
    ASSERT_TRUE(inventory.tryRestoreAt(2, ITEM_SLOT_MAIN_HAND, legacy));
    EXPECT_EQ(inventory.take(inventory.entry(2)).itemId, legacy.itemId);
    ASSERT_TRUE(inventory.tryEquip(ITEM_SLOT_RING1, legacy));
    EXPECT_EQ(inventory.take(inventory.entry(ITEM_SLOT_RING1)).itemId, legacy.itemId);
    pItemTable = alternate.get();
    ASSERT_TRUE(inventory.tryRestoreAt(1, Pointi(2, 2), Item(ITEM_LAST_VALID)));
    EXPECT_FALSE(inventory.tryRestoreAt(0, Pointi(0, 0), native));
}

GAME_TEST(Inventory, LegacyGridInsertionCachesFootprintAcrossGlobalChangesAndCopies) {
    auto alternate = std::make_unique<ItemTable>();
    alternate->itemSizes.fill({1, 1});
    alternate->itemSizes[ITEM_BRASS_RING] = {1, 2};
    ScopedInventoryItemTable table(alternate.get());
    Inventory inventory({3, 3}, 3);
    InventoryEntry added = inventory.add(Pointi(1, 1), Item(ITEM_BRASS_RING));
    ASSERT_TRUE(added);
    Inventory copied = inventory;
    alternate->itemSizes[ITEM_BRASS_RING] = {INT_MAX, INT_MAX};
    pItemTable = nullptr;
    EXPECT_EQ(added.geometry(), Recti(1, 1, 1, 2));
    EXPECT_EQ(copied.entry(added.index()).geometry(), added.geometry());
    EXPECT_EQ(inventory.take(added).itemId, ITEM_BRASS_RING);
    EXPECT_EQ(copied.take(copied.entry(Pointi(1, 2))).itemId, ITEM_BRASS_RING);
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), Sizei(3, 3)));
    EXPECT_TRUE(copied.canAdd(Pointi(0, 0), Sizei(3, 3)));
}

GAME_TEST(Inventory, RawBackedTakePreflightsMaximumAndReturnsOriginalLeaf) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({4, 4}, 5);
    Item item = rawBackedItem(static_cast<ItemId>(802));
    const InventoryItemGeometry geometry{item.itemId, {2, 2}};
    InventoryEntry stored = inventory.tryRestoreAt(4, Pointi(2, 2), item, geometry);
    ASSERT_TRUE(stored);
    for (int unsupported : {-1, 256, INT_MAX}) {
        stored->maxCharges = unsupported;
        EXPECT_THROW(inventory.take(stored), Exception);
        ASSERT_TRUE(stored);
        EXPECT_EQ(stored->maxCharges, unsupported);
        EXPECT_TRUE(std::ranges::equal(stored->mm8RawRecord->bytes(), item.mm8RawRecord->bytes()));
        EXPECT_EQ(stored.geometry(), Recti(2, 2, 2, 2));
        EXPECT_EQ(inventory.size(), 1);
        EXPECT_TRUE(inventory.entry(Pointi(3, 3)));
    }
    Item &physicalSlot = *stored; // take assigns this fixed record a null Item; its object lifetime does not end.
    stored->maxCharges = 16;
    Item taken = inventory.take(stored);
    EXPECT_EQ(taken.maxCharges, 16);
    EXPECT_TRUE(std::ranges::equal(taken.mm8RawRecord->bytes(), item.mm8RawRecord->bytes()));
    EXPECT_EQ(physicalSlot.itemId, ITEM_NULL);
    ASSERT_TRUE(physicalSlot.mm8RawRecord);
    EXPECT_EQ(physicalSlot.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 16);
    EXPECT_EQ(physicalSlot.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xad);
    EXPECT_EQ(physicalSlot.mm8RawRecord->rawDword(MM8ItemDword::NUMBER), 0);
    EXPECT_EQ(physicalSlot.mm8RawRecord->rawDword(MM8ItemDword::FLAGS), 0);
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), Sizei(4, 4)));
}

GAME_TEST(Inventory, RawBackedClearPreflightsEveryRecordBeforeMutation) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({4, 4}, 5);
    Item first = rawBackedItem(static_cast<ItemId>(800));
    Item second = rawBackedItem(static_cast<ItemId>(802));
    second.maxCharges = 256;
    InventoryEntry grid = inventory.tryRestoreAt(1, Pointi(0, 0), first, {first.itemId, {2, 2}});
    InventoryEntry equipment = inventory.tryRestoreAt(4, ITEM_SLOT_MAIN_HAND, second, {second.itemId, {1, 1}});
    ASSERT_TRUE(grid);
    ASSERT_TRUE(equipment);
    EXPECT_THROW(inventory.clear(), Exception);
    EXPECT_EQ(inventory.size(), 2);
    EXPECT_EQ(grid.geometry(), Recti(0, 0, 2, 2));
    EXPECT_TRUE(inventory.entry(Pointi(1, 1)));
    EXPECT_EQ(inventory.entry(ITEM_SLOT_MAIN_HAND).index(), 4);
    EXPECT_EQ(equipment->maxCharges, 256);
    EXPECT_TRUE(std::ranges::equal(grid->mm8RawRecord->bytes(), first.mm8RawRecord->bytes()));
    equipment->maxCharges = 16;
    EXPECT_NO_THROW(inventory.clear());
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_FALSE(inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), Sizei(4, 4)));
    Item legacy(ITEM_BRASS_RING);
    legacy.maxCharges = -1; // Without MM8 source backing, the legacy path retains its old clearing behavior.
    ASSERT_TRUE(inventory.tryRestoreAt(0, ITEM_SLOT_RING1, legacy));
    EXPECT_NO_THROW(inventory.clear());
}

GAME_TEST(Inventory, ClearPreflightsAndResetsAlreadyNullNativeBacking) {
    ScopedInventoryItemTable table(nullptr);
    Inventory inventory({3, 3}, 3);
    Item source = rawBackedItem(static_cast<ItemId>(802));
    InventoryEntry stored = inventory.tryRestoreAt(0, Pointi(0, 0), source, {source.itemId, {1, 1}});
    ASSERT_TRUE(stored);
    Item &emptyPhysicalSlot = *stored; // Existing fixed-record Item remains alive through assignment by take/clear.
    inventory.take(stored);
    ASSERT_EQ(emptyPhysicalSlot.itemId, ITEM_NULL);
    ASSERT_TRUE(emptyPhysicalSlot.mm8RawRecord);
    emptyPhysicalSlot.mm8RawRecord->setRawDword(MM8ItemDword::FLAGS, 0xf1234567);
    emptyPhysicalSlot.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 0x81);
    emptyPhysicalSlot.maxCharges = 256;
    InventoryEntry live = inventory.tryRestoreAt(1, Pointi(2, 2), source, {source.itemId, {1, 1}});
    ASSERT_TRUE(live);
    EXPECT_THROW(inventory.clear(), Exception);
    EXPECT_EQ(inventory.size(), 1);
    EXPECT_EQ(emptyPhysicalSlot.maxCharges, 256);
    EXPECT_EQ(emptyPhysicalSlot.mm8RawRecord->rawDword(MM8ItemDword::FLAGS), 0xf1234567);
    EXPECT_EQ(live.geometry(), Recti(2, 2, 1, 1));
    emptyPhysicalSlot.maxCharges = 13;
    inventory.clear();
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_EQ(emptyPhysicalSlot.itemId, ITEM_NULL);
    EXPECT_EQ(emptyPhysicalSlot.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 13);
    EXPECT_EQ(emptyPhysicalSlot.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xad);
    EXPECT_EQ(emptyPhysicalSlot.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 0);
    EXPECT_EQ(emptyPhysicalSlot.mm8RawRecord->rawDword(MM8ItemDword::FLAGS), 0);
    EXPECT_TRUE(inventory.canAdd(Pointi(0, 0), Sizei(3, 3)));
}
