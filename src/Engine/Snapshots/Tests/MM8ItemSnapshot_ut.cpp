#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Item.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"

#include "Library/Binary/BinaryTags.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string itemBytes(const MM8ItemRecord &record) {
    Blob result;
    serialize(record, &result);
    return std::string(result.str());
}

static MM8ItemRecord nativeItem(const MM8ItemFieldContext &context) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(context.itemId));
    result.setRawDword(MM8ItemDword::ENCHANTMENT, context.type == ITEM_TYPE_POTION ? UINT32_MAX : 24);
    result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 0x80000000);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, context.type == ITEM_TYPE_GOLD ? 1000000 : 72);
    result.setRawDword(MM8ItemDword::CHARGES, 0x80000000);
    result.setRawDword(MM8ItemDword::FLAGS, UINT32_MAX);
    result.setRawByte(MM8ItemByte::BODY_SLOT, 250); // Not interpreted by this scalar group.
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 255);
    result.setRawByte(MM8ItemByte::OWNER, 167);
    result.setRawByte(MM8ItemByte::PADDING, 91);
    result.setExpirationBits(0x8000000000000000ULL);
    return result;
}

UNIT_TEST(MM8ItemSnapshot, ExplicitTypeUnionsAndSignedFieldsRoundTripWithoutGlobalItemRanges) {
    for (const MM8ItemFieldContext &context : std::vector<MM8ItemFieldContext>{
            {static_cast<ItemId>(187), ITEM_TYPE_GOLD},
            {static_cast<ItemId>(220), ITEM_TYPE_POTION},
            {ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED}}) {
        SCOPED_TRACE(std::to_underlying(context.itemId));
        const MM8ItemRecord record = nativeItem(context);
        Item runtime;
        applyMM8ItemFields(record, context, &runtime);
        EXPECT_EQ(runtime.itemId, context.itemId);
        EXPECT_EQ(runtime.standardEnchantmentStrength, INT32_MIN);
        EXPECT_EQ(runtime.numCharges, INT32_MIN);
        EXPECT_EQ(runtime.maxCharges, 255);
        EXPECT_EQ(std::to_underlying(runtime.flags), UINT32_MAX);
        EXPECT_EQ(runtime.enchantmentExpirationTime.ticks(), INT64_MIN);
        EXPECT_EQ(runtime.lichJarCharacterIndex, -1);
        EXPECT_EQ(runtime.chestRerollSource, 0);
        if (context.type == ITEM_TYPE_POTION) {
            EXPECT_EQ(runtime.potionPower, -1);
            EXPECT_FALSE(runtime.standardEnchantment);
        } else {
            EXPECT_EQ(runtime.standardEnchantment, ATTRIBUTE_SKILL_UNARMED);
            EXPECT_EQ(runtime.potionPower, 0);
        }
        if (context.type == ITEM_TYPE_GOLD) {
            EXPECT_EQ(runtime.goldAmount, 1000000);
            EXPECT_EQ(runtime.specialEnchantment, ITEM_ENCHANTMENT_NULL);
        } else {
            EXPECT_EQ(std::to_underlying(runtime.specialEnchantment), 72u);
            EXPECT_EQ(runtime.goldAmount, 0);
        }
        const Item transferred = runtime;
        EXPECT_EQ(itemBytes(captureMM8ItemFields(transferred, context)), itemBytes(record));
    }
}

UNIT_TEST(MM8ItemSnapshot, EditsFollowBackingWhileBodyOwnerAndPaddingRemainExact) {
    const MM8ItemFieldContext context{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED};
    const MM8ItemRecord original = nativeItem(context);
    Item source;
    applyMM8ItemFields(original, context, &source);
    Item transferred = source;
    transferred.standardEnchantment = ATTRIBUTE_SPEED;
    transferred.standardEnchantmentStrength = 71;
    transferred.specialEnchantment = ITEM_ENCHANTMENT_NULL;
    transferred.numCharges = INT32_MAX;
    transferred.maxCharges = 0;
    transferred.flags = ITEM_IDENTIFIED;
    transferred.enchantmentExpirationTime = Time::fromTicks(INT64_MAX);
    MM8ItemRecord expected = original;
    expected.setRawDword(MM8ItemDword::ENCHANTMENT, 6); // Native standard-item row, unlike character scalar ordering.
    expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 71);
    expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0);
    expected.setRawDword(MM8ItemDword::CHARGES, INT32_MAX);
    expected.setRawDword(MM8ItemDword::FLAGS, 1);
    expected.setRawByte(MM8ItemByte::MAX_CHARGES, 0);
    expected.setExpirationBits(INT64_MAX);
    EXPECT_EQ(itemBytes(captureMM8ItemFields(transferred, context)), itemBytes(expected));
    EXPECT_EQ(itemBytes(*source.mm8RawRecord), itemBytes(original));
    EXPECT_EQ(source.numCharges, INT32_MIN);
}

UNIT_TEST(MM8ItemSnapshot, UnsupportedNativeCodesRefuseBeforeDestinationChanges) {
    const MM8ItemFieldContext context{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED};
    const MM8ItemRecord original = nativeItem(context);
    for (auto [field, value] : std::vector<std::pair<MM8ItemDword, uint32_t>>{
            {MM8ItemDword::NUMBER, 0}, {MM8ItemDword::NUMBER, 803},
            {MM8ItemDword::ENCHANTMENT, 25}, {MM8ItemDword::SPECIAL_ENCHANTMENT, 73}}) {
        MM8ItemRecord invalid = original;
        invalid.setRawDword(field, value);
        Item destination;
        destination.itemId = ITEM_ELVEN_SABER;
        destination.numCharges = 101;
        EXPECT_THROW(applyMM8ItemFields(invalid, context, &destination), Exception);
        EXPECT_EQ(destination.itemId, ITEM_ELVEN_SABER);
        EXPECT_EQ(destination.numCharges, 101);
        EXPECT_FALSE(destination.mm8RawRecord);
    }
    Item destination;
    EXPECT_THROW(applyMM8ItemFields(original, {context.itemId, ITEM_TYPE_INVALID}, &destination), Exception);
    EXPECT_THROW(applyMM8ItemFields(original, {ITEM_ELVEN_SABER, context.type}, &destination), Exception);
}

UNIT_TEST(MM8ItemSnapshot, UnsupportedRuntimeStateCannotDropFieldsOrReplaceOutput) {
    const MM8ItemFieldContext context{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED};
    const MM8ItemRecord original = nativeItem(context);
    Item source;
    applyMM8ItemFields(original, context, &source);
    const std::vector<std::function<void(Item *)>> corruptions = {
        [](Item *item) { item->mm8RawRecord.reset(); },
        [](Item *item) { item->mm6RawRecord.emplace(); },
        [](Item *item) { item->chestRerollSource = 1; },
        [](Item *item) { item->lichJarCharacterIndex = 0; },
        [](Item *item) { item->itemId = ITEM_ELVEN_SABER; },
        [](Item *item) { item->maxCharges = 256; },
        [](Item *item) { item->maxCharges = -1; },
        [](Item *item) { item->standardEnchantment = ATTRIBUTE_LEVEL; },
        [](Item *item) { item->specialEnchantment = static_cast<ItemEnchantment>(73); },
        [](Item *item) { item->potionPower = 2; },
        [](Item *item) { item->goldAmount = 2; }
    };
    for (size_t index = 0; index < corruptions.size(); ++index) {
        SCOPED_TRACE(index);
        Item invalid = source;
        corruptions[index](&invalid);
        MM8ItemRecord output = original;
        EXPECT_THROW(output = captureMM8ItemFields(invalid, context), Exception);
        EXPECT_EQ(itemBytes(output), itemBytes(original));
        EXPECT_EQ(itemBytes(*source.mm8RawRecord), itemBytes(original));
    }
    EXPECT_THROW(captureMM8ItemFields(source, {ITEM_ELVEN_SABER, context.type}), Exception);
    const MM8ItemFieldContext gold{static_cast<ItemId>(187), ITEM_TYPE_GOLD};
    Item invalidGold;
    applyMM8ItemFields(nativeItem(gold), gold, &invalidGold);
    invalidGold.specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION;
    EXPECT_THROW(captureMM8ItemFields(invalidGold, gold), Exception);
    const MM8ItemFieldContext potion{static_cast<ItemId>(220), ITEM_TYPE_POTION};
    Item invalidPotion;
    applyMM8ItemFields(nativeItem(potion), potion, &invalidPotion);
    invalidPotion.standardEnchantment = ATTRIBUTE_MIGHT;
    EXPECT_THROW(captureMM8ItemFields(invalidPotion, potion), Exception);
}

UNIT_TEST(MM8ItemSnapshot, LegacyItemSnapshotRefusesForeignBackingAndReconstructionClearsIt) {
    const MM8ItemFieldContext context{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED};
    Item runtime;
    applyMM8ItemFields(nativeItem(context), context, &runtime);
    Item_MM7 legacy{};
    legacy.itemId = 77;
    EXPECT_THROW(snapshot(runtime, &legacy, tags::context(ITEM_SLOT_INVALID)), Exception);
    EXPECT_EQ(legacy.itemId, 77);
    legacy.itemId = std::to_underlying(ITEM_ELVEN_SABER);
    reconstruct(legacy, &runtime);
    EXPECT_FALSE(runtime.mm8RawRecord);
    EXPECT_EQ(runtime.itemId, ITEM_ELVEN_SABER);
    EXPECT_NO_THROW(snapshot(runtime, &legacy, tags::context(ITEM_SLOT_INVALID)));
}
