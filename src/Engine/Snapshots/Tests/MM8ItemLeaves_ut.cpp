#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Item.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8ItemRecord &record) {
    Blob result;
    serialize(record, &result);
    return std::string(result.str());
}

static MM8ItemRecord patterned(int32_t number) {
    std::string bytes(36, '\0');
    for (int i = 0; i < 36; ++i)
        bytes[i] = static_cast<char>((i * 73 + 19) & 0xFF);
    MM8ItemRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    result.setRawDword(MM8ItemDword::NUMBER, std::bit_cast<uint32_t>(number));
    return result;
}

static MM8InventoryContext definitions() {
    const std::array<MM8InventoryItemDefinition, 3> entries = {{
        {{static_cast<ItemId>(187), ITEM_TYPE_GOLD}, Sizei(1, 1)},
        {{static_cast<ItemId>(220), ITEM_TYPE_POTION}, Sizei(1, 1)},
        {{static_cast<ItemId>(802), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
    }};
    return MM8InventoryContext(entries);
}

static MM8ItemRecord concrete(const MM8ItemFieldContext &context) {
    auto result = patterned(std::to_underlying(context.itemId));
    result.setRawDword(MM8ItemDword::ENCHANTMENT, context.type == ITEM_TYPE_POTION ? 12345 : 2);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, context.type == ITEM_TYPE_GOLD ? 7654321 : 3);
    return result;
}

UNIT_TEST(MM8ItemLeaves, NullAndEverySignedMarkerPreserveAllOpaqueBytesWithoutDefinitions) {
    const MM8InventoryContext noDefinitions(std::span<const MM8InventoryItemDefinition>{});
    for (int number = -7; number <= 0; ++number) {
        SCOPED_TRACE(number);
        const auto original = patterned(number);
        Item runtime;
        applyMM8WorldItem(original, noDefinitions, &runtime);
        EXPECT_EQ(std::to_underlying(runtime.itemId), number);
        EXPECT_EQ(runtime.maxCharges, original.rawByte(MM8ItemByte::MAX_CHARGES));
        EXPECT_EQ(std::to_underlying(runtime.flags), 0u);
        EXPECT_EQ(runtime.enchantmentExpirationTime.ticks(), 0);
        EXPECT_EQ(runtime.lichJarCharacterIndex, -1);
        EXPECT_EQ(runtime.chestRerollSource, 0);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(runtime, noDefinitions)), bytesOf(original));
        Item copy = runtime;
        copy.maxCharges = 255;
        auto expected = original;
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 255);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(copy, noDefinitions)), bytesOf(expected));
        EXPECT_EQ(bytesOf(*runtime.mm8RawRecord), bytesOf(original));
    }
}

UNIT_TEST(MM8ItemLeaves, ConcreteRoleUsesExplicitMM8UnionsAndRetainsWorldBody) {
    const auto context = definitions();
    for (int id : {187, 220, 802}) {
        const auto &definition = context.definition(static_cast<ItemId>(id)).fields;
        const auto original = concrete(definition);
        Item runtime;
        applyMM8WorldItem(original, context, &runtime);
        if (id == 187)
            EXPECT_EQ(runtime.goldAmount, 7654321);
        if (id == 220)
            EXPECT_EQ(runtime.potionPower, 12345);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(runtime, context)), bytesOf(original));
        EXPECT_EQ(runtime.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), original.rawByte(MM8ItemByte::BODY_SLOT));
    }
    Item destination;
    destination.itemId = ITEM_ELVEN_SABER;
    destination.numCharges = 71;
    for (int32_t number : {-8, INT32_MIN, 803, INT32_MAX, 801}) {
        EXPECT_THROW(applyMM8WorldItem(patterned(number), context, &destination), Exception);
        EXPECT_EQ(destination.itemId, ITEM_ELVEN_SABER);
        EXPECT_EQ(destination.numCharges, 71);
        EXPECT_FALSE(destination.mm8RawRecord);
    }
}

UNIT_TEST(MM8ItemLeaves, RawAbsentDefaultNullIsAnExplicitStrictRole) {
    const auto context = definitions();
    Item empty;
    EXPECT_EQ(bytesOf(captureMM8DefaultNullItem(empty)), std::string(36, '\0'));
    EXPECT_THROW(captureMM8WorldItem(empty, context), Exception);
    const std::vector<std::function<void(Item *)>> mutations = {
        [](auto *i) { i->itemId = static_cast<ItemId>(802); },
        [](auto *i) { i->itemId = static_cast<ItemId>(-1); },
        [](auto *i) { i->maxCharges = 1; }, [](auto *i) { i->numCharges = 1; },
        [](auto *i) { i->flags = ITEM_IDENTIFIED; }, [](auto *i) { i->mm8RawRecord.emplace(); },
        [](auto *i) { i->mm6RawRecord.emplace(); }, [](auto *i) { i->chestRerollSource = 1; },
        [](auto *i) { i->lichJarCharacterIndex = 0; }, [](auto *i) { i->enchantmentExpirationTime = Time::fromTicks(-1); },
    };
    for (const auto &mutate : mutations) {
        Item invalid;
        mutate(&invalid);
        EXPECT_THROW(captureMM8DefaultNullItem(invalid), Exception);
    }
}

UNIT_TEST(MM8ItemLeaves, OpaqueEditsAndForeignStateRefuseWithoutChangingSourceOrOutput) {
    const auto context = definitions();
    const std::vector<std::function<void(Item *)>> mutations = {
        [](auto *i) { i->potionPower = 1; }, [](auto *i) { i->goldAmount = 1; },
        [](auto *i) { i->standardEnchantment = ATTRIBUTE_MIGHT; },
        [](auto *i) { i->standardEnchantmentStrength = 1; },
        [](auto *i) { i->specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION; },
        [](auto *i) { i->numCharges = -1; }, [](auto *i) { i->flags = ITEM_IDENTIFIED; },
        [](auto *i) { i->enchantmentExpirationTime = Time::fromTicks(-1); },
        [](auto *i) { i->maxCharges = -1; }, [](auto *i) { i->maxCharges = 256; },
        [](auto *i) { i->mm6RawRecord.emplace(); }, [](auto *i) { i->chestRerollSource = 1; },
        [](auto *i) { i->lichJarCharacterIndex = 0; }, [](auto *i) { i->itemId = static_cast<ItemId>(-2); },
        [](auto *i) { i->mm8RawRecord.reset(); },
    };
    for (int number : {0, -1}) {
        const auto original = patterned(number);
        Item source;
        applyMM8WorldItem(original, context, &source);
        for (const auto &mutate : mutations) {
            Item invalid = source;
            mutate(&invalid);
            auto output = original;
            EXPECT_THROW(output = captureMM8WorldItem(invalid, context), Exception);
            EXPECT_EQ(bytesOf(output), bytesOf(original));
            EXPECT_EQ(bytesOf(*source.mm8RawRecord), bytesOf(original));
        }
    }
    const auto original = concrete(context.definition(static_cast<ItemId>(802)).fields);
    Item source;
    applyMM8WorldItem(original, context, &source);
    for (int foreign = 0; foreign < 3; ++foreign) {
        Item invalid = source;
        if (foreign == 0) invalid.mm6RawRecord.emplace();
        if (foreign == 1) invalid.lichJarCharacterIndex = 0;
        if (foreign == 2) invalid.chestRerollSource = 1;
        EXPECT_THROW(captureMM8WorldItem(invalid, context), Exception);
    }
}

UNIT_TEST(MM8ItemLeaves, GeneratedZeroCapturesTypedFieldsOverOnlyTheProvenZeroSeed) {
    const auto context = definitions();
    for (int id : {187, 220, 802}) {
        const auto &definition = context.definition(static_cast<ItemId>(id)).fields;
        Item fields;
        fields.itemId = definition.itemId;
        fields.standardEnchantmentStrength = INT32_MIN;
        fields.numCharges = INT32_MIN;
        fields.maxCharges = 255;
        fields.flags = ItemFlags(UINT32_MAX);
        fields.enchantmentExpirationTime = Time::fromTicks(INT64_MIN);
        if (id == 220) fields.potionPower = -1;
        else fields.standardEnchantment = ATTRIBUTE_SPEED;
        if (id == 187) fields.goldAmount = INT32_MAX;
        else fields.specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION;
        Item output;
        createMM8GeneratedItem(fields, definition, &output);
        EXPECT_FALSE(fields.mm8RawRecord);
        auto expected = MM8ItemRecord();
        expected.setRawDword(MM8ItemDword::NUMBER, id);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT, id == 220 ? UINT32_MAX : 6);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 0x80000000);
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT,
                             id == 187 ? INT32_MAX : std::to_underlying(ITEM_ENCHANTMENT_OF_PROTECTION));
        expected.setRawDword(MM8ItemDword::CHARGES, 0x80000000);
        expected.setRawDword(MM8ItemDword::FLAGS, UINT32_MAX);
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 255);
        expected.setExpirationBits(0x8000000000000000ULL);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(output, context)), bytesOf(expected));
        createMM8GeneratedItem(fields, definition, &fields); // Source/output aliasing is safe.
        EXPECT_EQ(bytesOf(*fields.mm8RawRecord), bytesOf(expected));
    }
}

UNIT_TEST(MM8ItemLeaves, GeneratedRebindReinterpretsOldUnionBitsBeforePublishingNewTypedMeaning) {
    const auto context = definitions();
    const auto oldDefinition = context.definition(static_cast<ItemId>(802)).fields;
    auto original = concrete(oldDefinition);
    original.setRawDword(MM8ItemDword::FLAGS, 0x87654320);
    Item source;
    applyMM8WorldItem(original, context, &source);
    source.numCharges = 55; // Current typed edits must be captured before NUMBER changes.
    const auto oldCaptured = captureMM8ItemFields(source, oldDefinition);
    for (int id : {187, 220}) {
        const auto &newDefinition = context.definition(static_cast<ItemId>(id)).fields;
        Item rebound;
        rebindMM8GeneratedItem(source, oldDefinition, newDefinition, 1, &rebound);
        auto expected = oldCaptured;
        expected.setRawDword(MM8ItemDword::NUMBER, id);
        expected.setRawDword(MM8ItemDword::FLAGS, oldCaptured.rawDword(MM8ItemDword::FLAGS) | 1);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(rebound, context)), bytesOf(expected));
        EXPECT_EQ(rebound.numCharges, 55);
        if (id == 187) {
            EXPECT_EQ(rebound.goldAmount, 3);
            EXPECT_EQ(rebound.specialEnchantment, ITEM_ENCHANTMENT_NULL);
            EXPECT_EQ(rebound.standardEnchantment, ATTRIBUTE_INTELLIGENCE);
        } else {
            EXPECT_EQ(rebound.potionPower, 2);
            EXPECT_FALSE(rebound.standardEnchantment);
            EXPECT_EQ(std::to_underlying(rebound.specialEnchantment), 3);
        }
    }
    const auto newDefinition = context.definition(static_cast<ItemId>(220)).fields;
    rebindMM8GeneratedItem(source, oldDefinition, newDefinition, 1, &source);
    EXPECT_EQ(source.potionPower, 2);
    EXPECT_EQ(original.rawDword(MM8ItemDword::FLAGS), 0x87654320u);
    source.itemId = oldDefinition.itemId;
    EXPECT_THROW(captureMM8ItemFields(source, oldDefinition), Exception); // Imported scalar checks stay strict.
}

UNIT_TEST(MM8ItemLeaves, GeneratedOperationsRejectUnsupportedUnionsAndForeignOrExistingSeedsAtomically) {
    const auto context = definitions();
    const auto weapon = context.definition(static_cast<ItemId>(802)).fields;
    const auto potion = context.definition(static_cast<ItemId>(220)).fields;
    const auto gold = context.definition(static_cast<ItemId>(187)).fields;
    Item destination;
    destination.itemId = ITEM_ELVEN_SABER;
    destination.numCharges = 77;
    Item source;
    applyMM8WorldItem(concrete(potion), context, &source); // Potion power12345 cannot be a standard code.
    EXPECT_THROW(rebindMM8GeneratedItem(source, potion, weapon, 1, &destination), Exception);
    EXPECT_EQ(destination.itemId, ITEM_ELVEN_SABER);
    EXPECT_EQ(destination.numCharges, 77);
    applyMM8WorldItem(concrete(gold), context, &source); // Gold amount7654321 cannot be a special code.
    EXPECT_THROW(rebindMM8GeneratedItem(source, gold, weapon, 1, &destination), Exception);
    EXPECT_THROW(createMM8GeneratedItem(source, gold, &destination), Exception);
    Item fresh;
    fresh.itemId = weapon.itemId;
    const std::vector<std::function<void(Item *)>> mutations = {
        [](auto *i) { i->mm6RawRecord.emplace(); }, [](auto *i) { i->lichJarCharacterIndex = 0; },
        [](auto *i) { i->chestRerollSource = 1; }, [](auto *i) { i->maxCharges = 256; },
        [](auto *i) { i->potionPower = 1; }, [](auto *i) { i->specialEnchantment = static_cast<ItemEnchantment>(73); },
    };
    for (const auto &mutate : mutations) {
        Item invalid = fresh;
        mutate(&invalid);
        EXPECT_THROW(createMM8GeneratedItem(invalid, weapon, &destination), Exception);
        EXPECT_EQ(destination.itemId, ITEM_ELVEN_SABER);
        EXPECT_EQ(destination.numCharges, 77);
        EXPECT_FALSE(destination.mm8RawRecord);
    }
    EXPECT_THROW(createMM8GeneratedItem(fresh, {weapon.itemId, ITEM_TYPE_INVALID}, &destination), Exception);
    EXPECT_THROW(rebindMM8GeneratedItem(source, weapon, potion, 0, &destination), Exception);
}
