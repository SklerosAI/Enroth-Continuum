#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

#include "Utility/Exception.h"

static ItemId chestItemId(int id) { return static_cast<ItemId>(id); }

static MM8InventoryContext chestDefinitions() {
    const std::array<MM8InventoryItemDefinition, 3> definitions = {{
        {{chestItemId(800), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
        {{chestItemId(801), ITEM_TYPE_ARMOUR}, Sizei(3, 2)},
        {{chestItemId(802), ITEM_TYPE_POTION}, Sizei(2, 2)},
    }};
    return MM8InventoryContext(definitions);
}

static std::string chestBytes(const Chest_MM7 &wire) {
    return {reinterpret_cast<const char *>(&wire), sizeof(wire)};
}

static std::string chestItemBytes(const MM8ItemRecord &item) {
    return {reinterpret_cast<const char *>(item.bytes().data()), item.bytes().size()};
}

static MM8ItemRecord chestRawItem(int id, int seed = 0) {
    std::array<std::byte, 36> bytes;
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::byte>((i * 73 + seed * 31) & 0xFF);
    auto result = std::bit_cast<MM8ItemRecord>(bytes);
    result.setRawDword(MM8ItemDword::NUMBER, std::bit_cast<uint32_t>(id));
    if (id > 0) {
        result.setRawDword(MM8ItemDword::ENCHANTMENT, 2);
        result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 3);
    }
    return result;
}

static void setChestItem(Chest_MM7 *wire, int index, const MM8ItemRecord &item) {
    wire->items[index] = std::bit_cast<Item_MM7>(item);
}

static MM8ItemRecord chestItem(const Chest_MM7 &wire, int index) {
    return std::bit_cast<MM8ItemRecord>(wire.items[index]);
}

static Chest_MM7 emptyChestWire() {
    Chest_MM7 wire{};
    wire.chestTypeId = 60000; // No lookup in the live legacy chest table is permitted.
    wire.flags = 0xFEDC;
    for (int i = 0; i < 140; ++i)
        setChestItem(&wire, i, chestRawItem(0, i));
    return wire;
}

static void placeChestItem(Chest_MM7 *wire, int index, Pointi position, Sizei footprint, int width,
                           const MM8ItemRecord &item) {
    setChestItem(wire, index, item);
    const int anchor = position.y * width + position.x;
    for (int y = position.y; y < position.y + footprint.h; ++y)
        for (int x = position.x; x < position.x + footprint.w; ++x) {
            const int cell = y * width + x;
            wire->inventoryMatrix[cell] = cell == anchor ? index + 1 : -(anchor + 1);
        }
}

static Chest_MM7 chestFixture() {
    auto wire = emptyChestWire();
    placeChestItem(&wire, 2, Pointi(0, 0), Sizei(1, 1), 5, chestRawItem(800));
    placeChestItem(&wire, 3, Pointi(1, 0), Sizei(1, 1), 5, chestRawItem(800)); // Identical bytes, distinct owners.
    placeChestItem(&wire, 139, Pointi(3, 2), Sizei(2, 2), 5, chestRawItem(802));
    setChestItem(&wire, 100, chestRawItem(801, 19)); // Supported hidden item, beyond the20-cell visible grid.
    for (int id = -7; id <= -1; ++id)
        setChestItem(&wire, id + 15, chestRawItem(id, id + 32));
    for (int cell = 20; cell < 140; ++cell)
        wire.inventoryMatrix[cell] = static_cast<int16_t>(cell * 211 - 23000); // Dormant words are not links.
    wire.inventoryMatrix[20] = INT16_MIN;
    wire.inventoryMatrix[139] = INT16_MAX;
    return wire;
}

UNIT_TEST(MM8ChestSnapshot, AllPhysicalOwnersAndOpaqueMatrixTailRoundTrip) {
    const auto definitions = chestDefinitions();
    const auto original = chestFixture();
    const auto before = chestBytes(original);
    Chest chest;
    applyMM8Chest(original, Sizei(5, 4), definitions, &chest);
    EXPECT_EQ(chest.chestTypeId, 60000);
    EXPECT_EQ(std::to_underlying(chest.flags), 0xFEDC);
    EXPECT_EQ(chest.inventory.size(), 11);
    EXPECT_EQ(chest.inventory.entry(139).geometry(), Recti(3, 2, 2, 2));
    EXPECT_EQ(chest.inventory.entry(Pointi(4, 3)).index(), 139);
    EXPECT_EQ(chest.inventory.entry(100).zone(), INVENTORY_ZONE_STASH);
    for (int id = -7; id <= -1; ++id) {
        const auto entry = chest.inventory.entry(id + 15);
        ASSERT_TRUE(static_cast<bool>(entry));
        EXPECT_EQ(entry->itemId, chestItemId(id));
        EXPECT_EQ(entry.zone(), INVENTORY_ZONE_STASH);
    }
    Chest_MM7 result{};
    captureMM8Chest(chest, definitions, &result);
    EXPECT_EQ(chestBytes(result), before);
    EXPECT_EQ(chestBytes(original), before);
}

UNIT_TEST(MM8ChestSnapshot, NullAndRandomLeavesNeedNoPositiveDefinition) {
    const MM8InventoryContext noDefinitions(std::span<const MM8InventoryItemDefinition>{});
    auto original = emptyChestWire();
    for (int id = -7; id <= -1; ++id)
        setChestItem(&original, id + 140, chestRawItem(id, id + 18));
    Chest chest;
    applyMM8Chest(original, Sizei(14, 10), noDefinitions, &chest);
    EXPECT_EQ(chest.inventory.size(), 7);
    Chest_MM7 result{};
    captureMM8Chest(chest, noDefinitions, &result);
    EXPECT_EQ(chestBytes(result), chestBytes(original));
}

UNIT_TEST(MM8ChestSnapshot, FullStashRetainsEveryPhysicalIndexBeyondTheVisibleGrid) {
    const auto definitions = chestDefinitions();
    auto original = emptyChestWire();
    for (int index = 0; index < 140; ++index)
        setChestItem(&original, index, chestRawItem(800, index));
    Chest chest;
    applyMM8Chest(original, Sizei(1, 1), definitions, &chest);
    EXPECT_EQ(chest.inventory.size(), 140);
    EXPECT_FALSE(chest.inventory.canStash());
    for (int index = 0; index < 140; ++index) {
        ASSERT_TRUE(static_cast<bool>(chest.inventory.entry(index)));
        EXPECT_EQ(chest.inventory.entry(index).zone(), INVENTORY_ZONE_STASH);
    }
    Chest_MM7 result{};
    captureMM8Chest(chest, definitions, &result);
    EXPECT_EQ(chestBytes(result), chestBytes(original));
}

UNIT_TEST(MM8ChestSnapshot, RemovalAndReinsertionRetainCurrentNullBackingAndItemBody) {
    const auto definitions = chestDefinitions();
    const auto original = chestFixture();
    Chest chest;
    applyMM8Chest(original, Sizei(5, 4), definitions, &chest);
    chest.inventory.entry(139)->maxCharges = 16;
    const Item moved = chest.inventory.take(chest.inventory.entry(139));
    auto expectedVacated = chestItem(original, 139);
    expectedVacated.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    expectedVacated.reset();
    Chest_MM7 removed{};
    captureMM8Chest(chest, definitions, &removed);
    EXPECT_EQ(chestItemBytes(chestItem(removed, 139)), chestItemBytes(expectedVacated));
    EXPECT_EQ(removed.inventoryMatrix[13], 0);
    const InventoryItemGeometry footprint{chestItemId(802), Sizei(2, 2)};
    const auto inserted = chest.inventory.tryAdd(Pointi(3, 2), moved, footprint);
    ASSERT_TRUE(static_cast<bool>(inserted));
    EXPECT_EQ(inserted.index(), 0); // Native destination allocator uses the first empty owner.
    Chest_MM7 result{};
    captureMM8Chest(chest, definitions, &result);
    EXPECT_EQ(result.inventoryMatrix[13], 1);
    auto expectedMoved = chestItem(original, 139);
    expectedMoved.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    EXPECT_EQ(chestItemBytes(chestItem(result, 0)), chestItemBytes(expectedMoved));
    EXPECT_EQ(chestItemBytes(chestItem(result, 139)), chestItemBytes(expectedVacated));
    for (int cell = 20; cell < 140; ++cell)
        EXPECT_EQ(result.inventoryMatrix[cell], original.inventoryMatrix[cell]);
}

UNIT_TEST(MM8ChestSnapshot, MarkerTransferRetainsOpaquePayloadWithoutRerollInterpretation) {
    const auto definitions = chestDefinitions();
    const auto original = chestFixture();
    Chest chest;
    applyMM8Chest(original, Sizei(5, 4), definitions, &chest);
    const Item moved = chest.inventory.take(chest.inventory.entry(8));
    const auto inserted = chest.inventory.tryStash(moved);
    ASSERT_TRUE(static_cast<bool>(inserted));
    EXPECT_EQ(inserted.index(), 0);
    Chest_MM7 result{};
    captureMM8Chest(chest, definitions, &result);
    EXPECT_EQ(chestItemBytes(chestItem(result, 0)), chestItemBytes(chestItem(original, 8)));
    EXPECT_EQ(chestItem(result, 8).rawDword(MM8ItemDword::NUMBER), 0);
    EXPECT_EQ(chest.inventory.entry(0)->chestRerollSource, 0);
}

UNIT_TEST(MM8ChestSnapshot, MalformedVisibleGraphsRefuseWithoutRepairOrPartialPublication) {
    const auto definitions = chestDefinitions();
    const auto original = chestFixture();
    const std::vector<std::function<void(Chest_MM7 *)>> changes = {
        [](auto *wire) { wire->inventoryMatrix[0] = 141; },
        [](auto *wire) { wire->inventoryMatrix[2] = -21; },
        [](auto *wire) { wire->inventoryMatrix[2] = -3; }, // Follower cycle, not a footprint.
        [](auto *wire) { wire->inventoryMatrix[2] = 3; }, // Duplicate physical owner.
        [](auto *wire) { wire->inventoryMatrix[12] = 101; }, // Overlapping3x2 and2x2 footprints.
        [](auto *wire) { wire->inventoryMatrix[14] = 0; }, // Missing2x2 follower.
        [](auto *wire) { wire->inventoryMatrix[2] = 1; }, // Null owner.
        [](auto *wire) { wire->inventoryMatrix[2] = 9; }, // Random marker has no footprint.
        [](auto *wire) { wire->inventoryMatrix[13] = 0; }, // Dangling followers.
        [](auto *wire) { wire->inventoryMatrix[13] = 0; wire->inventoryMatrix[14] = 140; }, // Crosses right edge.
        [](auto *wire) { wire->items[139].itemId = 803; }, // Late unsupported leaf.
        [](auto *wire) { wire->items[139].itemId = -8; },
    };
    for (size_t i = 0; i < changes.size(); ++i) {
        SCOPED_TRACE(i);
        auto malformed = original;
        changes[i](&malformed);
        const auto before = chestBytes(malformed);
        Chest destination;
        applyMM8Chest(original, Sizei(5, 4), definitions, &destination);
        EXPECT_THROW(applyMM8Chest(malformed, Sizei(5, 4), definitions, &destination), Exception);
        Chest_MM7 after{};
        captureMM8Chest(destination, definitions, &after);
        EXPECT_EQ(chestBytes(after), chestBytes(original));
        EXPECT_EQ(chestBytes(malformed), before);
    }
}

UNIT_TEST(MM8ChestSnapshot, ExplicitGeometryAndSizeRefusalsAreAtomic) {
    const auto definitions = chestDefinitions();
    const auto original = chestFixture();
    Chest destination;
    applyMM8Chest(original, Sizei(5, 4), definitions, &destination);
    for (const Sizei size : {Sizei(0, 4), Sizei(-1, 4), Sizei(5, 0), Sizei(141, 1),
                            Sizei(14, 11), Sizei(std::numeric_limits<int>::max(), 2)})
        EXPECT_THROW(applyMM8Chest(original, size, definitions, &destination), Exception);
    const MM8InventoryItemDefinition changed = {{chestItemId(802), ITEM_TYPE_POTION}, Sizei(1, 1)};
    const auto wrongDefinitions = std::array{
        MM8InventoryItemDefinition{{chestItemId(800), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
        MM8InventoryItemDefinition{{chestItemId(801), ITEM_TYPE_ARMOUR}, Sizei(3, 2)}, changed};
    const MM8InventoryContext wrong(wrongDefinitions);
    EXPECT_THROW(applyMM8Chest(original, Sizei(5, 4), wrong, &destination), Exception);
    Chest_MM7 output = emptyChestWire();
    const auto before = chestBytes(output);
    EXPECT_THROW(captureMM8Chest(destination, wrong, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
    captureMM8Chest(destination, definitions, &output);
    EXPECT_EQ(chestBytes(output), chestBytes(original));
}

UNIT_TEST(MM8ChestSnapshot, LateCaptureRefusalPreservesOutputAndSource) {
    const auto definitions = chestDefinitions();
    Chest chest;
    applyMM8Chest(chestFixture(), Sizei(5, 4), definitions, &chest);
    chest.inventory.entry(139)->maxCharges = 256;
    auto output = emptyChestWire();
    const auto before = chestBytes(output);
    EXPECT_THROW(captureMM8Chest(chest, definitions, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
    EXPECT_EQ(chest.inventory.entry(139)->maxCharges, 256);
    chest.inventory.entry(139)->maxCharges = 8;
    chest.inventory.entry(139)->mm8RawRecord.reset();
    EXPECT_THROW(captureMM8Chest(chest, definitions, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
    EXPECT_FALSE(chest.inventory.entry(139)->mm8RawRecord.has_value());
}

UNIT_TEST(MM8ChestSnapshot, DefaultOrForeignOwnersCannotUseSourceBackedCapture) {
    const auto definitions = chestDefinitions();
    Chest chest;
    auto output = emptyChestWire();
    const auto before = chestBytes(output);
    EXPECT_THROW(captureMM8Chest(chest, definitions, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
    applyMM8Chest(chestFixture(), Sizei(5, 4), definitions, &chest);
    chest.inventory.entry(139)->chestRerollSource = 255;
    EXPECT_THROW(captureMM8Chest(chest, definitions, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
    chest.inventory.entry(139)->chestRerollSource = 0;
    chest.mm6Pages.emplace_back();
    EXPECT_THROW(captureMM8Chest(chest, definitions, &output), Exception);
    EXPECT_EQ(chestBytes(output), before);
}
