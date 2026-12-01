#include "MM8ItemSnapshot.h"

#include <bit>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Item.h"

#include "MM8InventorySnapshot.h"

#include "Utility/Exception.h"

static_assert(std::is_nothrow_move_assignable_v<Item>);
static_assert(std::to_underlying(ATTRIBUTE_FIRST_ENCHANTABLE) == 0 && std::to_underlying(ATTRIBUTE_LAST_ENCHANTABLE) == 23);
static_assert(std::to_underlying(ITEM_ENCHANTMENT_LAST_VALID) == 72);

static void requireContext(const MM8ItemFieldContext &context, uint32_t nativeId) {
    const int id = std::to_underlying(context.itemId);
    if (id < 1 || id > 802 || nativeId != static_cast<uint32_t>(id) || context.type < ITEM_TYPE_FIRST || context.type > ITEM_TYPE_LAST)
        throw Exception("MM8 item field projection needs a matching nonempty native definition");
}

static int32_t signedDword(const MM8ItemRecord &record, MM8ItemDword field) {
    return std::bit_cast<int32_t>(record.rawDword(field));
}

void applyMM8ItemFields(const MM8ItemRecord &src, const MM8ItemFieldContext &context, Item *dst) {
    requireContext(context, src.rawDword(MM8ItemDword::NUMBER));
    const uint32_t enchantment = src.rawDword(MM8ItemDword::ENCHANTMENT);
    const uint32_t special = src.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT);
    if (context.type != ITEM_TYPE_POTION && enchantment > 24)
        throw Exception("Native MM8 standard enchantment has no runtime attribute encoding");
    if (context.type != ITEM_TYPE_GOLD && special > 72)
        throw Exception("Native MM8 special enchantment has no supported native row");
    Item staged;
    staged.itemId = context.itemId;
    if (context.type == ITEM_TYPE_POTION)
        staged.potionPower = signedDword(src, MM8ItemDword::ENCHANTMENT);
    else if (enchantment)
        staged.standardEnchantment = static_cast<Attribute>(enchantment - 1);
    staged.standardEnchantmentStrength = signedDword(src, MM8ItemDword::ENCHANTMENT_STRENGTH);
    if (context.type == ITEM_TYPE_GOLD)
        staged.goldAmount = signedDword(src, MM8ItemDword::SPECIAL_ENCHANTMENT);
    else
        staged.specialEnchantment = static_cast<ItemEnchantment>(special);
    staged.numCharges = signedDword(src, MM8ItemDword::CHARGES);
    staged.flags = ItemFlags(src.rawDword(MM8ItemDword::FLAGS));
    staged.maxCharges = src.rawByte(MM8ItemByte::MAX_CHARGES);
    staged.enchantmentExpirationTime = Time::fromTicks(std::bit_cast<int64_t>(src.expirationBits()));
    staged.mm8RawRecord = src;
    *dst = std::move(staged);
}

MM8ItemRecord captureMM8ItemFields(const Item &src, const MM8ItemFieldContext &context) {
    if (!src.mm8RawRecord || src.mm6RawRecord || src.chestRerollSource || src.lichJarCharacterIndex != -1)
        throw Exception("MM8 item field capture needs native backing and neutral foreign-title fields");
    requireContext(context, src.mm8RawRecord->rawDword(MM8ItemDword::NUMBER));
    if (src.itemId != context.itemId)
        throw Exception("MM8 item creation or transformation is outside scalar field capture");
    if (src.maxCharges < 0 || src.maxCharges > UINT8_MAX)
        throw Exception("Runtime MM8 maximum charges exceed native byte capacity");
    uint32_t enchantment = 0;
    if (context.type == ITEM_TYPE_POTION) {
        if (src.standardEnchantment)
            throw Exception("A native MM8 potion cannot also encode a standard enchantment");
        enchantment = std::bit_cast<uint32_t>(src.potionPower);
    } else {
        if (src.potionPower)
            throw Exception("A native MM8 non-potion cannot also encode potion power");
        if (src.standardEnchantment) {
            const int attribute = std::to_underlying(*src.standardEnchantment);
            if (attribute < 0 || attribute > 23)
                throw Exception("Runtime item attribute has no native MM8 standard enchantment");
            enchantment = attribute + 1;
        }
    }
    uint32_t special = std::to_underlying(src.specialEnchantment);
    if (context.type == ITEM_TYPE_GOLD) {
        if (special)
            throw Exception("Native MM8 gold cannot also encode a special enchantment");
        special = std::bit_cast<uint32_t>(src.goldAmount);
    } else if (src.goldAmount || special > 72) {
        throw Exception("Runtime special enchantment has no native MM8 field encoding");
    }
    MM8ItemRecord result = *src.mm8RawRecord;
    result.setRawDword(MM8ItemDword::ENCHANTMENT, enchantment);
    result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, std::bit_cast<uint32_t>(src.standardEnchantmentStrength));
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, special);
    result.setRawDword(MM8ItemDword::CHARGES, std::bit_cast<uint32_t>(src.numCharges));
    result.setRawDword(MM8ItemDword::FLAGS, std::to_underlying(src.flags));
    result.setRawByte(MM8ItemByte::MAX_CHARGES, src.maxCharges);
    result.setExpirationBits(std::bit_cast<uint64_t>(src.enchantmentExpirationTime.ticks()));
    return result;
}

static void requireForeignNeutral(const Item &item) {
    if (item.mm6RawRecord || item.chestRerollSource || item.lichJarCharacterIndex != -1)
        throw Exception("Native MM8 leaf contains foreign-title item state");
}

static void requireOpaqueFieldsNeutral(const Item &item) {
    requireForeignNeutral(item);
    if (item.potionPower || item.goldAmount || item.standardEnchantment || item.standardEnchantmentStrength ||
        item.specialEnchantment != ITEM_ENCHANTMENT_NULL || item.numCharges || item.flags || item.enchantmentExpirationTime.ticks())
        throw Exception("Opaque MM8 NULL/marker leaf has unsupported runtime field edits");
}

static bool isOpaqueLeaf(int32_t number) {
    return number >= -7 && number <= 0;
}

void applyMM8WorldItem(const MM8ItemRecord &src, const MM8InventoryContext &context, Item *dst) {
    const int32_t number = std::bit_cast<int32_t>(src.rawDword(MM8ItemDword::NUMBER));
    if (number >= 1 && number <= 802) {
        applyMM8ItemFields(src, context.definition(static_cast<ItemId>(number)).fields, dst);
        return;
    }
    if (!isOpaqueLeaf(number))
        throw Exception("Native MM8 world item is neither a supported concrete, NULL nor random-marker leaf");
    Item staged;
    staged.itemId = static_cast<ItemId>(number);
    staged.maxCharges = src.rawByte(MM8ItemByte::MAX_CHARGES);
    staged.mm8RawRecord = src;
    *dst = std::move(staged);
}

MM8ItemRecord captureMM8WorldItem(const Item &src, const MM8InventoryContext &context) {
    requireForeignNeutral(src);
    if (!src.mm8RawRecord)
        throw Exception("MM8 world leaf capture requires original backing; default NULL has its own explicit role");
    const int32_t number = std::bit_cast<int32_t>(src.mm8RawRecord->rawDword(MM8ItemDword::NUMBER));
    if (number >= 1 && number <= 802)
        return captureMM8ItemFields(src, context.definition(static_cast<ItemId>(number)).fields);
    if (!isOpaqueLeaf(number) || std::to_underlying(src.itemId) != number)
        throw Exception("MM8 opaque leaf changed its original native NUMBER");
    requireOpaqueFieldsNeutral(src);
    if (src.maxCharges < 0 || src.maxCharges > UINT8_MAX)
        throw Exception("Runtime MM8 opaque leaf maximum charges exceed their native byte");
    MM8ItemRecord result = *src.mm8RawRecord;
    result.setRawByte(MM8ItemByte::MAX_CHARGES, src.maxCharges);
    return result;
}

MM8ItemRecord captureMM8DefaultNullItem(const Item &src) {
    requireOpaqueFieldsNeutral(src);
    if (src.itemId != ITEM_NULL || src.mm8RawRecord || src.maxCharges)
        throw Exception("Explicit MM8 default NULL requires raw-absent neutral item state");
    return MM8ItemRecord();
}

void createMM8GeneratedItem(const Item &fields, const MM8ItemFieldContext &context, Item *dst) {
    requireForeignNeutral(fields);
    if (fields.mm8RawRecord)
        throw Exception("Fresh MM8 generation cannot replace existing native backing");
    requireContext(context, static_cast<uint32_t>(std::to_underlying(fields.itemId)));
    MM8ItemRecord zeroGenerated;
    zeroGenerated.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(context.itemId));
    Item staged = fields;
    staged.mm8RawRecord = zeroGenerated;
    const MM8ItemRecord captured = captureMM8ItemFields(staged, context);
    applyMM8ItemFields(captured, context, dst);
}

void rebindMM8GeneratedItem(const Item &src, const MM8ItemFieldContext &oldDefinition,
                          const MM8ItemFieldContext &newDefinition, uint32_t flagsToSet, Item *dst) {
    MM8ItemRecord staged = captureMM8ItemFields(src, oldDefinition);
    requireContext(newDefinition, static_cast<uint32_t>(std::to_underlying(newDefinition.itemId)));
    staged.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(newDefinition.itemId));
    staged.setRawDword(MM8ItemDword::FLAGS, staged.rawDword(MM8ItemDword::FLAGS) | flagsToSet);
    applyMM8ItemFields(staged, newDefinition, dst);
}
