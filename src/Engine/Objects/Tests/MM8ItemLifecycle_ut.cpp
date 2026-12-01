#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Item.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8ItemRecord &record) {
    Blob blob;
    serialize(record, &blob);
    return std::string(blob.str());
}

static MM8ItemRecord originalRecord(uint32_t number) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, number);
    record.setRawDword(MM8ItemDword::ENCHANTMENT, 2);
    record.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 3);
    record.setRawDword(MM8ItemDword::FLAGS, UINT32_MAX);
    record.setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    record.setRawByte(MM8ItemByte::PADDING, 91);
    record.setRawByte(MM8ItemByte::OWNER, 201);
    record.setRawByte(MM8ItemByte::BODY_SLOT, 16);
    record.setExpirationBits(UINT64_MAX);
    return record;
}

UNIT_TEST(MM8ItemLifecycle, NativeResetRetainsCurrentMaximumAndPaddingOnTheExistingItemOwner) {
    const auto original = originalRecord(1);
    Item item;
    applyMM8ItemFields(original, {static_cast<ItemId>(1), ITEM_TYPE_SINGLE_HANDED}, &item);
    item.maxCharges = 16;
    item.numCharges = 77;
    item.Reset();
    EXPECT_EQ(item.itemId, ITEM_NULL);
    EXPECT_EQ(item.maxCharges, 16);
    EXPECT_EQ(item.numCharges, 0);
    EXPECT_EQ(std::to_underlying(item.flags), 0u);
    EXPECT_EQ(item.lichJarCharacterIndex, -1);
    auto expected = original;
    expected.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    expected.reset();
    EXPECT_EQ(bytesOf(captureMM8WorldItem(item, MM8InventoryContext({}))), bytesOf(expected));
    EXPECT_EQ(original.rawByte(MM8ItemByte::MAX_CHARGES), 8);
    EXPECT_EQ(original.rawByte(MM8ItemByte::PADDING), 91);
}

UNIT_TEST(MM8ItemLifecycle, ResetOfOpaqueNullClearsDormantBytesButInvalidCurrentMaximumRefusesAtomically) {
    const auto original = originalRecord(0);
    Item item;
    applyMM8WorldItem(original, MM8InventoryContext({}), &item);
    for (int maximum : {-1, 256}) {
        item.maxCharges = maximum;
        EXPECT_THROW(item.Reset(), Exception);
        ASSERT_TRUE(item.mm8RawRecord);
        EXPECT_EQ(bytesOf(*item.mm8RawRecord), bytesOf(original));
        EXPECT_EQ(item.maxCharges, maximum);
    }
    item.maxCharges = 8;
    item.Reset();
    auto expected = original;
    expected.reset();
    EXPECT_EQ(bytesOf(*item.mm8RawRecord), bytesOf(expected));
}

UNIT_TEST(MM8ItemLifecycle, ResetWithoutMM8BackingKeepsLegacyValueResetAndRejectsMixedOwners) {
    Item legacy;
    legacy.itemId = ITEM_ELVEN_SABER;
    legacy.maxCharges = 99;
    legacy.mm6RawRecord.emplace();
    legacy.Reset();
    EXPECT_EQ(legacy.itemId, ITEM_NULL);
    EXPECT_EQ(legacy.maxCharges, 0);
    EXPECT_FALSE(legacy.mm6RawRecord);
    EXPECT_FALSE(legacy.mm8RawRecord);
    Item mixed;
    mixed.mm8RawRecord = originalRecord(0);
    mixed.mm6RawRecord.emplace();
    EXPECT_THROW(mixed.Reset(), Exception);
    EXPECT_TRUE(mixed.mm6RawRecord);
    EXPECT_TRUE(mixed.mm8RawRecord);
}
