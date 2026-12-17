#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Inventory.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static ItemId nativeId(int id) { return static_cast<ItemId>(id); }

static MM8InventoryContext context() {
    const std::array<MM8InventoryItemDefinition, 4> definitions = {{
        {{nativeId(800), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
        {{nativeId(801), ITEM_TYPE_ARMOUR}, Sizei(3, 2)},
        {{nativeId(802), ITEM_TYPE_POTION}, Sizei(2, 2)},
        {{nativeId(187), ITEM_TYPE_GOLD}, Sizei(1, 1)},
    }};
    return MM8InventoryContext(definitions);
}

template<class Record>
static std::string bytesOf(const Record &record) {
    Blob result;
    serialize(record, &result);
    return std::string(result.str());
}

static MM8CharacterRecord emptyBacking(unsigned int seed = 3) {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 0xFF);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    for (int index = 0; index < 138; ++index) {
        auto item = result.rawItem(index);
        item.setRawDword(MM8ItemDword::NUMBER, 0); // Other dormant null bytes are deliberately arbitrary.
        result.replaceRawItem(index, item);
    }
    for (int cell = 0; cell < 126; ++cell)
        result.setRawInventoryCell(cell, 0);
    for (int slot = 0; slot < 16; ++slot)
        result.setRawEquipmentLink(slot, 0);
    return result;
}

static MM8ItemRecord sourceItem(int id, int body = 0) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, id);
    result.setRawDword(MM8ItemDword::FLAGS, 0x87654321);
    result.setRawByte(MM8ItemByte::BODY_SLOT, body);
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    result.setRawByte(MM8ItemByte::OWNER, 201);
    result.setRawByte(MM8ItemByte::PADDING, 91);
    result.setExpirationBits(0xFEDCBA9876543210ULL);
    return result;
}

static void place(MM8CharacterRecord *record, int index, Pointi point, Sizei size, const MM8ItemRecord &item) {
    record->replaceRawItem(index, item);
    const int anchor = point.y * 14 + point.x;
    for (int y = point.y; y < point.y + size.h; ++y)
        for (int x = point.x; x < point.x + size.w; ++x) {
            const int cell = y * 14 + x;
            record->setRawInventoryCell(cell, cell == anchor ? index + 1 : -(anchor + 1));
        }
}

static MM8CharacterRecord fixture() {
    MM8CharacterRecord result = emptyBacking();
    // Two legitimate byte-identical items are not one instance, and must never be deduplicated.
    place(&result, 0, Pointi(0, 0), Sizei(1, 1), sourceItem(800));
    place(&result, 3, Pointi(1, 0), Sizei(1, 1), sourceItem(800));
    place(&result, 125, Pointi(12, 7), Sizei(2, 2), sourceItem(802));
    for (int slot = 0; slot < 16; ++slot) {
        result.replaceRawItem(8 + slot, sourceItem(801, slot + 1));
        result.setRawEquipmentLink(slot, 9 + slot);
    }
    return result;
}

static InventoryItemGeometry geometry(int id, const MM8InventoryContext &definitions) {
    return {nativeId(id), definitions.definition(nativeId(id)).footprint};
}

UNIT_TEST(MM8InventorySnapshot, EmptyOpaqueSlotsAndAllEquipmentRoundTripWithoutGlobalDefinitions) {
    const auto definitions = context();
    for (const MM8CharacterRecord &original : {emptyBacking(), fixture()}) {
        CharacterInventory inventory;
        applyMM8Inventory(original, definitions, &inventory);
        MM8CharacterRecord result;
        captureMM8Inventory(inventory, original, definitions, &result);
        EXPECT_EQ(bytesOf(result), bytesOf(original));
        if (inventory.size()) {
            EXPECT_EQ(inventory.size(), 19);
            EXPECT_EQ(inventory.entry(125).geometry(), Recti(12, 7, 2, 2));
            EXPECT_EQ(inventory.entry(0)->itemId, nativeId(800));
            EXPECT_EQ(inventory.entry(3)->itemId, nativeId(800));
            for (int slot = 1; slot <= 16; ++slot)
                EXPECT_EQ(inventory.entry(static_cast<ItemSlot>(slot)).index(), 7 + slot);
        }
    }
    const MM8InventoryContext noDefinitions(std::span<const MM8InventoryItemDefinition>{});
    CharacterInventory empty;
    const auto original = emptyBacking();
    applyMM8Inventory(original, noDefinitions, &empty);
    auto result = original;
    captureMM8Inventory(empty, original, noDefinitions, &result);
    EXPECT_EQ(bytesOf(result), bytesOf(original));
}

UNIT_TEST(MM8InventorySnapshot, MalformedGraphsAndUnsupportedRecordsRefuseWithoutRepairOrPublication) {
    using Mutation = std::function<void(MM8CharacterRecord *)>;
    const std::vector<Mutation> mutations = {
        [](auto *r) { r->setRawInventoryCell(111, 0); }, // Missing follower.
        [](auto *r) { r->setRawInventoryCell(111, -110); }, // Wrong anchor identity.
        [](auto *r) { r->setRawInventoryCell(4, -5); }, // Cyclic follower.
        [](auto *r) { r->setRawInventoryCell(5, -6); },
        [](auto *r) { r->setRawInventoryCell(4, 1); }, // Same physical item, two anchors.
        [](auto *r) { r->replaceRawItem(124, sourceItem(800)); r->setRawInventoryCell(111, 125); }, // Overlap.
        [](auto *r) { r->setRawInventoryCell(110, 127); }, // Extra native record reference.
        [](auto *r) { r->setRawInventoryCell(125, INT32_MIN); },
        [](auto *r) { r->setRawEquipmentLink(15, 138); },
        [](auto *r) { r->setRawEquipmentLink(15, -1); },
        [](auto *r) { r->setRawEquipmentLink(15, 1); }, // Grid/equipment duplicate.
        [](auto *r) { r->setRawEquipmentLink(15, 9); }, // Equipment duplicate.
        [](auto *r) { r->replaceRawItem(0, MM8ItemRecord()); }, // Referenced null.
        [](auto *r) { r->replaceRawItem(124, sourceItem(800)); }, // Nonempty ordinary orphan.
        [](auto *r) { r->replaceRawItem(125, sourceItem(799)); }, // Missing definition.
        [](auto *r) { r->replaceRawItem(23, sourceItem(801, 0)); },
        [](auto *r) { auto i = sourceItem(802); i.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 73); r->replaceRawItem(125, i); },
    };
    const auto definitions = context();
    const auto original = fixture();
    CharacterInventory destination;
    applyMM8Inventory(original, definitions, &destination);
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto malformed = original;
        mutations[i](&malformed);
        const std::string before = bytesOf(malformed);
        EXPECT_THROW(applyMM8Inventory(malformed, definitions, &destination), Exception);
        auto retained = original;
        captureMM8Inventory(destination, original, definitions, &retained);
        EXPECT_EQ(bytesOf(retained), bytesOf(original));
        EXPECT_EQ(bytesOf(malformed), before);
        EXPECT_THROW(captureMM8Inventory(destination, malformed, definitions, &retained), Exception);
        EXPECT_EQ(bytesOf(retained), bytesOf(original));
    }
    auto tooWide = fixture();
    tooWide.setRawInventoryCell(110, 0);
    tooWide.setRawInventoryCell(111, 126); //2x2 item at right edge cannot fit; never reflow it.
    EXPECT_THROW(applyMM8Inventory(tooWide, definitions, &destination), Exception);
}

UNIT_TEST(MM8InventorySnapshot, SourceBackingFollowsTransferAndCurrentMaximumSurvivesVacatingAndClear) {
    const auto definitions = context();
    const auto source = fixture();
    const auto target = emptyBacking(17);
    CharacterInventory first, second;
    applyMM8Inventory(source, definitions, &first);
    applyMM8Inventory(target, definitions, &second);
    first.entry(125)->maxCharges = 16; // Recharge before removing; vacated byte25 must be CURRENT16.
    Item transferred = first.take(first.entry(125));
    EXPECT_EQ(transferred.maxCharges, 16);
    EXPECT_EQ(transferred.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 91);
    ASSERT_TRUE(second.tryAdd(Pointi(12, 7), transferred, geometry(802, definitions)));
    EXPECT_EQ(second.entry(Pointi(12, 7)).index(), 0); // Native first free ordinary physical record.
    auto firstCaptured = source;
    auto secondCaptured = target;
    captureMM8Inventory(first, source, definitions, &firstCaptured);
    captureMM8Inventory(second, target, definitions, &secondCaptured);
    auto vacated = source.rawItem(125);
    vacated.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    vacated.reset();
    EXPECT_EQ(bytesOf(firstCaptured.rawItem(125)), bytesOf(vacated));
    auto moved = captureMM8ItemFields(transferred, definitions.definition(nativeId(802)).fields);
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(0)), bytesOf(moved));
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(1)), bytesOf(target.rawItem(1)));
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(137)), bytesOf(target.rawItem(137)));
    second.clear();
    captureMM8Inventory(second, target, definitions, &secondCaptured);
    moved.reset();
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(0)), bytesOf(moved));
    auto explicitlyClearedNull = target.rawItem(1);
    explicitlyClearedNull.reset();
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(1)), bytesOf(explicitlyClearedNull));
    auto extraClearedNull = target.rawItem(137);
    extraClearedNull.reset();
    EXPECT_EQ(bytesOf(secondCaptured.rawItem(137)), bytesOf(extraClearedNull)); // All138 retained owners now reset.
    EXPECT_EQ(bytesOf(source), bytesOf(fixture()));
}

UNIT_TEST(MM8InventorySnapshot, EquipUnequipAndGridMovesRetainPhysicalOwnershipAndUnknownItemBytes) {
    const auto definitions = context();
    const auto original = fixture();
    CharacterInventory inventory;
    applyMM8Inventory(original, definitions, &inventory);
    Item moved = inventory.take(inventory.entry(125));
    Item oldEquipment = inventory.take(inventory.entry(ITEM_SLOT_ARMOUR));
    ASSERT_TRUE(inventory.tryRestoreAt(125, ITEM_SLOT_ARMOUR, moved, geometry(802, definitions)));
    ASSERT_TRUE(inventory.tryRestoreAt(11, Pointi(9, 7), oldEquipment, geometry(801, definitions)));
    auto expected = original;
    auto record = original.rawItem(125);
    record.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(ITEM_SLOT_ARMOUR));
    expected.replaceRawItem(125, record);
    record = original.rawItem(11); // Native unequip/cursor/grid insertion retains the previous body byte.
    expected.replaceRawItem(11, record);
    for (int cell : {110, 111, 124, 125})
        expected.setRawInventoryCell(cell, 0);
    place(&expected, 11, Pointi(9, 7), Sizei(3, 2), record);
    expected.setRawEquipmentLink(3, 126);
    auto captured = original;
    captureMM8Inventory(inventory, original, definitions, &captured);
    EXPECT_EQ(bytesOf(captured), bytesOf(expected));
    moved = inventory.take(inventory.entry(125));
    ASSERT_TRUE(inventory.tryRestoreAt(125, Pointi(12, 7), moved, geometry(802, definitions)));
    captureMM8Inventory(inventory, original, definitions, &captured);
    EXPECT_EQ(captured.rawItem(125).rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(captured.rawEquipmentLink(3), 0);
}

UNIT_TEST(MM8InventorySnapshot, LateRuntimeRefusalsAndAliasedCaptureNeverDamageOriginalBacking) {
    const auto definitions = context();
    const auto original = fixture();
    CharacterInventory inventory;
    applyMM8Inventory(original, definitions, &inventory);
    inventory.entry(0)->numCharges = 77;
    inventory.entry(125)->specialEnchantment = static_cast<ItemEnchantment>(73);
    auto destination = original;
    EXPECT_THROW(captureMM8Inventory(inventory, original, definitions, &destination), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
    inventory.entry(125)->specialEnchantment = ITEM_ENCHANTMENT_NULL;
    inventory.entry(125)->mm8RawRecord.reset();
    EXPECT_THROW(captureMM8Inventory(inventory, destination, definitions, &destination), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
    applyMM8Inventory(original, definitions, &inventory);
    Item fabricated;
    fabricated.itemId = nativeId(800);
    ASSERT_TRUE(inventory.tryAdd(Pointi(2, 0), fabricated, geometry(800, definitions)));
    EXPECT_THROW(captureMM8Inventory(inventory, original, definitions, &destination), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
    applyMM8Inventory(original, definitions, &inventory);
    inventory.entry(0)->numCharges = 77;
    captureMM8Inventory(inventory, destination, definitions, &destination);
    EXPECT_EQ(destination.rawItem(0).rawDword(MM8ItemDword::CHARGES), 77);
    EXPECT_EQ(bytesOf(original), bytesOf(fixture()));
    EXPECT_THROW(captureMM8Inventory(CharacterInventory(), original, definitions, &destination), Exception);
}

UNIT_TEST(MM8InventorySnapshot, InvalidCurrentMaximumRefusesTakeAndClearBeforeChangingGraphOrEmptyBacking) {
    const auto definitions = context();
    const auto original = fixture();
    CharacterInventory inventory;
    applyMM8Inventory(original, definitions, &inventory);
    for (int value : {-1, 256}) {
        inventory.entry(125)->maxCharges = value;
        EXPECT_THROW(inventory.take(inventory.entry(125)), Exception);
        EXPECT_EQ(inventory.size(), 19);
        EXPECT_EQ(inventory.entry(125).geometry(), Recti(12, 7, 2, 2));
        inventory.entry(125)->maxCharges = 8;
        inventory.entry(23)->maxCharges = value; // Last equipment record: clear must preflight every owner.
        EXPECT_THROW(inventory.clear(), Exception);
        EXPECT_EQ(inventory.size(), 19);
        EXPECT_EQ(inventory.entry(ITEM_SLOT_RING6).index(), 23);
        inventory.entry(23)->maxCharges = 8;
        auto captured = original;
        captureMM8Inventory(inventory, original, definitions, &captured);
        EXPECT_EQ(bytesOf(captured), bytesOf(original));
    }
}

UNIT_TEST(MM8InventorySnapshot, DefinitionCatalogOwnsValuesAndRejectsAmbiguousBindings) {
    std::vector<MM8InventoryItemDefinition> input = {{{nativeId(802), ITEM_TYPE_POTION}, Sizei(2, 2)}};
    MM8InventoryContext owned(input);
    input.clear();
    EXPECT_EQ(owned.definition(nativeId(802)).footprint, Sizei(2, 2));
    EXPECT_THROW(owned.definition(nativeId(801)), Exception);
    for (const MM8InventoryItemDefinition &bad : std::vector<MM8InventoryItemDefinition>{
            {{ITEM_NULL, ITEM_TYPE_POTION}, Sizei(1, 1)}, {{nativeId(803), ITEM_TYPE_POTION}, Sizei(1, 1)},
            {{nativeId(802), ITEM_TYPE_INVALID}, Sizei(1, 1)}, {{nativeId(802), ITEM_TYPE_POTION}, Sizei(0, 1)},
            {{nativeId(802), ITEM_TYPE_POTION}, Sizei(1, -1)}}) {
        input = {bad};
        EXPECT_THROW((MM8InventoryContext(input)), Exception);
    }
    input = {{{nativeId(802), ITEM_TYPE_POTION}, Sizei(2, 2)}, {{nativeId(802), ITEM_TYPE_GOLD}, Sizei(1, 1)}};
    EXPECT_THROW((MM8InventoryContext(input)), Exception);
}

UNIT_TEST(MM8InventorySnapshot, GridOwnersRetainAllBodyByteEncodingsAndVacantSeedAccessIsReadOnly) {
    const auto definitions = context();
    for (int body : {0, 1, 16, 17, 255}) {
        auto original = fixture();
        original.replaceRawItem(125, sourceItem(802, body));
        CharacterInventory runtime;
        applyMM8Inventory(original, definitions, &runtime);
        auto captured = original;
        captureMM8Inventory(runtime, original, definitions, &captured);
        EXPECT_EQ(bytesOf(captured), bytesOf(original));
        const Item seed = runtime.vacantItem(1);
        ASSERT_TRUE(seed.mm8RawRecord);
        EXPECT_EQ(bytesOf(*seed.mm8RawRecord), bytesOf(original.rawItem(1)));
        EXPECT_THROW((void) runtime.vacantItem(0), Exception);
        EXPECT_THROW((void) runtime.vacantItem(-1), Exception);
        EXPECT_THROW((void) runtime.vacantItem(138), Exception);
        captureMM8Inventory(runtime, original, definitions, &captured);
        EXPECT_EQ(bytesOf(captured), bytesOf(original));
    }
}


UNIT_TEST(MM8InventorySnapshot, EveryExtraRecordRetainsGridEquipmentOrUnlinkedOwnership) {
    const auto definitions = context();
    for (int index = 126; index < 138; ++index) {
        for (int location = 0; location < 18; ++location) {
            SCOPED_TRACE(index);
            SCOPED_TRACE(location);
            auto original = emptyBacking();
            if (location == 0) {
                place(&original, index, Pointi(12, 7), Sizei(2, 2), sourceItem(802));
            } else if (location <= 16) {
                original.replaceRawItem(index, sourceItem(801, location));
                original.setRawEquipmentLink(location - 1, index + 1);
            } else {
                original.replaceRawItem(index, sourceItem(800, 91)); // No invented grid/equipment ownership.
            }
            CharacterInventory runtime;
            applyMM8Inventory(original, definitions, &runtime);
            EXPECT_EQ(runtime.capacity(), 138);
            EXPECT_EQ(runtime.allocationCapacity(), 126);
            ASSERT_TRUE(runtime.entry(index));
            EXPECT_EQ(runtime.entry(index).zone(), location == 0 ? INVENTORY_ZONE_GRID :
                location <= 16 ? INVENTORY_ZONE_EQUIPMENT : INVENTORY_ZONE_STASH);
            auto captured = emptyBacking(19);
            captureMM8Inventory(runtime, original, definitions, &captured);
            EXPECT_EQ(bytesOf(captured), bytesOf(original));
        }
    }
}

UNIT_TEST(MM8InventorySnapshot, RetainedReserveNeverWidensTheNativeOrdinaryAllocator) {
    const auto definitions = context();
    auto original = emptyBacking();
    for (int index = 0; index < 110; ++index)
        place(&original, index, Pointi(index % 14, index / 14), Sizei(1, 1), sourceItem(800));
    for (int index = 110; index < 126; ++index) {
        original.replaceRawItem(index, sourceItem(801, index - 109));
        original.setRawEquipmentLink(index - 110, index + 1);
    }
    for (int index = 126; index < 138; ++index)
        original.replaceRawItem(index, sourceItem(800));
    // All ordinary records are occupied, but grid cells remain. A linked extra must restore without allocator use.
    original.setRawInventoryCell(125, 138);
    CharacterInventory runtime;
    applyMM8Inventory(original, definitions, &runtime);
    ASSERT_EQ(runtime.size(), 138);
    EXPECT_FALSE(runtime.canAdd(Pointi(12, 8), Sizei(1, 1)));
    EXPECT_FALSE(runtime.findSpace(Sizei(1, 1)));
    EXPECT_FALSE(runtime.tryAdd(*runtime.entry(126), geometry(800, definitions)));
    Item extra = runtime.take(runtime.entry(137));
    EXPECT_FALSE(runtime.canAdd(Pointi(12, 8), Sizei(1, 1))); // Freeing an extra is not a new allocator slot.
    EXPECT_FALSE(runtime.tryAdd(extra, geometry(800, definitions)));
    Item ordinary = runtime.take(runtime.entry(0));
    auto added = runtime.tryAdd(Pointi(0, 0), extra, geometry(800, definitions));
    ASSERT_TRUE(added);
    EXPECT_EQ(added.index(), 0);
    auto captured = original;
    captureMM8Inventory(runtime, original, definitions, &captured);
    EXPECT_EQ(captured.rawItem(137).rawDword(MM8ItemDword::NUMBER), 0u);
    EXPECT_EQ(captured.rawItem(0).rawDword(MM8ItemDword::NUMBER), 800u);
    EXPECT_EQ(runtime.capacity(), 138);
    EXPECT_EQ(CharacterInventory().capacity(), 126);
    EXPECT_EQ(CharacterInventory::forMM6().allocationCapacity(), 138);
    (void) ordinary;
}

UNIT_TEST(MM8InventorySnapshot, ExtraItemsFollowTransferMutationAndNativeResetWithoutAliasing) {
    const auto definitions = context();
    auto source = emptyBacking();
    source.replaceRawItem(137, sourceItem(800));
    auto target = emptyBacking(17);
    CharacterInventory first, second;
    applyMM8Inventory(source, definitions, &first);
    applyMM8Inventory(target, definitions, &second);
    first.entry(137)->maxCharges = 33;
    Item item = first.take(first.entry(137));
    ASSERT_TRUE(second.tryAdd(Pointi(1, 1), item, geometry(800, definitions)));
    auto firstSaved = source;
    auto secondSaved = target;
    captureMM8Inventory(first, source, definitions, &firstSaved);
    captureMM8Inventory(second, target, definitions, &secondSaved);
    auto reset = source.rawItem(137);
    reset.setRawByte(MM8ItemByte::MAX_CHARGES, 33);
    reset.reset();
    EXPECT_EQ(bytesOf(firstSaved.rawItem(137)), bytesOf(reset));
    EXPECT_EQ(secondSaved.rawItem(0).rawByte(MM8ItemByte::OWNER), 201);
    EXPECT_EQ(secondSaved.rawItem(0).rawByte(MM8ItemByte::PADDING), 91);
    EXPECT_EQ(secondSaved.rawItem(0).rawByte(MM8ItemByte::MAX_CHARGES), 33);
    second.clear();
    captureMM8Inventory(second, target, definitions, &secondSaved);
    EXPECT_EQ(bytesOf(secondSaved.rawItem(0)), bytesOf(reset));
    auto extraCleared = target.rawItem(137);
    extraCleared.reset();
    EXPECT_EQ(bytesOf(secondSaved.rawItem(137)), bytesOf(extraCleared));
}

UNIT_TEST(MM8InventorySnapshot, ExtraRecordMarkersAndInvalidRolesRefuseBeforePublication) {
    const auto definitions = context();
    const auto original = emptyBacking();
    CharacterInventory runtime;
    applyMM8Inventory(original, definitions, &runtime);
    for (int index = 126; index < 138; ++index) {
        for (uint32_t number : {803u, 0xffffffffu, 0xfffffffeu, 799u}) {
            SCOPED_TRACE(index);
            SCOPED_TRACE(number);
            auto malformed = original;
            auto raw = sourceItem(800);
            raw.setRawDword(MM8ItemDword::NUMBER, number);
            malformed.replaceRawItem(index, raw);
            EXPECT_THROW(applyMM8Inventory(malformed, definitions, &runtime), Exception);
            auto unchanged = original;
            captureMM8Inventory(runtime, original, definitions, &unchanged);
            EXPECT_EQ(bytesOf(unchanged), bytesOf(original));
        }
    }
}
