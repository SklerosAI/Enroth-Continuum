#include "MM8LiveItems.h"

#include <vector>
#include <utility>
#include <bit>

#include "Engine/Engine.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"

static void requireMM8ItemTable() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !pItemTable)
        throw Exception("Native MM8 item operation needs the active MM8 item catalogue");
}

MM8ItemFieldContext mm8::liveItemDefinition(ItemId id) {
    requireMM8ItemTable();
    if (std::to_underlying(id) < 1 || std::to_underlying(id) > 802)
        throw Exception("Native MM8 item operation needs a concrete native definition");
    const ItemType type = pItemTable->items[id].type;
    if (type < ITEM_TYPE_FIRST || type > ITEM_TYPE_LAST)
        throw Exception("Native MM8 item definition has an unknown type");
    return {id, type};
}

MM8InventoryContext mm8::liveInventoryContext() {
    requireMM8ItemTable();
    std::vector<MM8InventoryItemDefinition> definitions;
    definitions.reserve(802);
    for (int number = 1; number <= 802; ++number) {
        const ItemId id = static_cast<ItemId>(number);
        definitions.push_back({liveItemDefinition(id), pItemTable->itemSizes[id]});
    }
    return MM8InventoryContext(definitions);
}

std::array<Sizei, 8> mm8::nativeChestSizes() {
    std::array<Sizei, 8> result;
    result.fill(Sizei(9, 9));
    return result;
}

void mm8::replaceItemIdPreservingUnion(Item *item, ItemId id, uint32_t flagsToSet) {
    const MM8ItemFieldContext oldDefinition = liveItemDefinition(item->itemId);
    const MM8ItemFieldContext newDefinition = liveItemDefinition(id);
    Item staged;
    rebindMM8GeneratedItem(*item, oldDefinition, newDefinition, flagsToSet, &staged);
    *item = std::move(staged);
}

void mm8::rebindGeneratedItem(Item *item, ItemId id, uint32_t flagsToSet) {
    replaceItemIdPreservingUnion(item, id, flagsToSet);
}

static void setItemIntoNull(Item *item, const MM8ItemFieldContext &definition, uint32_t flagsToSet) {
    if (item->itemId != ITEM_NULL)
        throw Exception("Native MM8 by-ID insertion requires a null source owner");
    // Empty roles have no positive definition lookup. Current MAX is checked by the world codec when backed.
    MM8ItemRecord record = item->mm8RawRecord ? captureMM8WorldItem(*item, MM8InventoryContext({})) : captureMM8DefaultNullItem(*item);
    record.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(definition.itemId));
    record.setRawDword(MM8ItemDword::FLAGS, record.rawDword(MM8ItemDword::FLAGS) | flagsToSet);
    Item staged;
    applyMM8ItemFields(record, definition, &staged);
    *item = std::move(staged);
}

void mm8::setItemIdIntoNull(Item *item, ItemId id, uint32_t flagsToSet) {
    setItemIntoNull(item, liveItemDefinition(id), flagsToSet);
}

void mm8::initializeSpecialItem(MM8ItemRecord *record, ItemId id) {
    liveItemDefinition(id);
    if (record->rawDword(MM8ItemDword::NUMBER) != static_cast<uint32_t>(std::to_underlying(id)))
        throw Exception("Native MM8 InitSpecial requires matching source and template IDs");
    const ItemData &definition = pItemTable->items[id];
    if (definition.rarity != RARITY_SPECIAL)
        return;
    int standard = 0;
    if (definition.standardEnchantment) {
        const int attribute = std::to_underlying(*definition.standardEnchantment);
        if (attribute < 0 || attribute > 23)
            throw Exception("Native MM8 InitSpecial template has an unsupported standard attribute");
        standard = attribute + 1;
    }
    const int special = std::to_underlying(definition.specialEnchantment);
    if (special < 0 || special > 72 ||
        definition.standardEnchantmentStrength < INT8_MIN || definition.standardEnchantmentStrength > INT8_MAX)
        throw Exception("Native MM8 InitSpecial template has unsupported enchantment encodings or signed-byte strength");
    MM8ItemRecord staged = *record;
    staged.setRawDword(MM8ItemDword::ENCHANTMENT, standard);
    staged.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, special);
    staged.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH,
                      std::bit_cast<uint32_t>(static_cast<int32_t>(definition.standardEnchantmentStrength)));
    *record = std::move(staged);
}

void mm8::initializeSpecialItem(Item *item) {
    const MM8ItemFieldContext definition = liveItemDefinition(item->itemId);
    MM8ItemRecord record = captureMM8ItemFields(*item, definition);
    initializeSpecialItem(&record, item->itemId);
    Item staged;
    applyMM8ItemFields(record, definition, &staged);
    *item = std::move(staged);
}

InventoryEntry mm8::addItemById(CharacterInventory *inventory, ItemId id, uint32_t flagsToSet) {
    const MM8ItemFieldContext fields = liveItemDefinition(id);
    return addItemById(inventory, MM8InventoryItemDefinition{fields, pItemTable->itemSizes[id]}, flagsToSet);
}

InventoryEntry mm8::addItemById(CharacterInventory *inventory, const MM8InventoryItemDefinition &definition, uint32_t flagsToSet) {
    if ((inventory->capacity() != 126 && inventory->capacity() != 138) ||
        inventory->allocationCapacity() != 126 || inventory->gridSize() != Sizei(14, 9))
        throw Exception("Native MM8 by-ID insertion needs the ordinary126-owner character inventory");
    const Sizei footprint = definition.footprint;
    if (footprint.isEmpty())
        throw Exception("Native MM8 by-ID insertion needs an explicit positive footprint");
    const auto position = inventory->findSpace(footprint);
    if (!position)
        return {};
    for (int index = 0; index < inventory->allocationCapacity(); ++index) {
        if (inventory->entry(index))
            continue;
        Item item = inventory->vacantItem(index);
        setItemIntoNull(&item, definition.fields, flagsToSet);
        return inventory->tryRestoreAt(index, *position, item, {definition.fields.itemId, footprint});
    }
    return {};
}
