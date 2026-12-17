#include "MM8InventorySnapshot.h"

#include <array>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Inventory.h"

#include "Utility/Exception.h"

#include "MM8CharacterRecord.h"

static_assert(std::is_nothrow_move_assignable_v<CharacterInventory>);
static_assert(std::to_underlying(ITEM_SLOT_FIRST_VALID) == 1 && std::to_underlying(ITEM_SLOT_LAST_VALID) == 16);

MM8InventoryContext::MM8InventoryContext(std::span<const MM8InventoryItemDefinition> definitions)
    : _definitions(definitions.begin(), definitions.end()) {
    std::array<bool, 803> seen{};
    for (const auto &definition : _definitions) {
        const int id = std::to_underlying(definition.fields.itemId);
        if (id < 1 || id > 802 || seen[id] || definition.fields.type < ITEM_TYPE_FIRST ||
            definition.fields.type > ITEM_TYPE_LAST || definition.footprint.isEmpty())
            throw Exception("MM8 inventory definitions need unique native IDs, known types and positive footprints");
        seen[id] = true;
    }
}

const MM8InventoryItemDefinition &MM8InventoryContext::definition(ItemId itemId) const {
    for (const auto &definition : _definitions)
        if (definition.fields.itemId == itemId)
            return definition;
    throw Exception("Native MM8 inventory item {} has no explicit definition", std::to_underlying(itemId));
}

struct NativeGraph {
    std::array<int32_t, 126> grid{};
    std::array<int32_t, 16> equipment{};
};

static NativeGraph graphOf(const CharacterInventory &inventory, const MM8InventoryContext &context) {
    if (inventory.capacity() != 138 || inventory.allocationCapacity() != 126 || inventory.gridSize() != Sizei(14, 9))
        throw Exception("Native MM8 inventory requires138 retained records,126 allocator slots and a14x9 grid");
    NativeGraph graph;
    int entries = 0;
    for (const auto entry : inventory.entries()) {
        ++entries;
        const int index = entry.index();
        if (index < 0 || index >= 138)
            throw Exception("Runtime MM8 item has no native physical record");
        const auto &definition = context.definition(entry->itemId);
        if (entry.zone() == INVENTORY_ZONE_GRID) {
            const Recti rectangle = entry.geometry();
            if (rectangle.size() != definition.footprint || rectangle.x < 0 || rectangle.y < 0 ||
                rectangle.w > 14 || rectangle.h > 9 || rectangle.x > 14 - rectangle.w || rectangle.y > 9 - rectangle.h)
                throw Exception("Runtime MM8 item geometry disagrees with its native definition or grid");
            const int anchor = rectangle.y * 14 + rectangle.x;
            for (int y = rectangle.y; y < rectangle.y + rectangle.h; ++y)
                for (int x = rectangle.x; x < rectangle.x + rectangle.w; ++x) {
                    const int cell = y * 14 + x;
                    if (graph.grid[cell])
                        throw Exception("Runtime MM8 inventory footprints overlap");
                    graph.grid[cell] = cell == anchor ? index + 1 : -(anchor + 1);
                }
        } else if (entry.zone() == INVENTORY_ZONE_EQUIPMENT) {
            const int slot = std::to_underlying(entry.slot()) - 1;
            if (slot < 0 || slot >= 16 || graph.equipment[slot])
                throw Exception("Runtime MM8 equipment has an unsupported or duplicated slot");
            graph.equipment[slot] = index + 1;
        } else if (entry.zone() == INVENTORY_ZONE_STASH && index >= 126) {
            // Native extra records can be positive without a visible link. Keep their physical owner, not a guessed cell.
        } else {
            throw Exception("Runtime MM8 inventory contains an unsupported storage zone");
        }
    }
    if (entries != inventory.size())
        throw Exception("Runtime MM8 inventory contains inconsistent empty records");
    return graph;
}

static Item readItem(const MM8CharacterRecord &src, int index, int body, const MM8InventoryContext &context) {
    const MM8ItemRecord record = src.rawItem(index);
    const uint32_t id = record.rawDword(MM8ItemDword::NUMBER);
    if (id < 1 || id > 802 || (body >= 0 && record.rawByte(MM8ItemByte::BODY_SLOT) != body))
        throw Exception("Native MM8 inventory references an unsupported item or conflicting body byte");
    Item result;
    applyMM8ItemFields(record, context.definition(static_cast<ItemId>(id)).fields, &result);
    return result;
}

static CharacterInventory decodeInventory(const MM8CharacterRecord &src, const MM8InventoryContext &context) {
    CharacterInventory staged = CharacterInventory::forMM8();
    std::array<bool, 138> claimed{};
    for (int cell = 0; cell < 126; ++cell) {
        const int32_t value = src.rawInventoryCell(cell);
        if (value < -126 || value > 138)
            throw Exception("Native MM8 grid value exceeds the native cell or record range");
        if (value <= 0)
            continue;
        const int index = value - 1;
        if (claimed[index])
            throw Exception("Native MM8 item occupies multiple graph anchors");
        const Item item = readItem(src, index, -1, context);
        const auto &definition = context.definition(item.itemId);
        const InventoryItemGeometry geometry{item.itemId, definition.footprint};
        if (!staged.tryRestoreAt(index, Pointi(cell % 14, cell / 14), item, geometry))
            throw Exception("Native MM8 item cannot occupy its saved grid footprint");
        claimed[index] = true;
    }
    for (int slot = 0; slot < 16; ++slot) {
        const int32_t value = src.rawEquipmentLink(slot);
        if (value < 0 || value > 138)
            throw Exception("Native MM8 equipment references an unsupported physical record");
        if (!value)
            continue;
        const int index = value - 1;
        if (claimed[index])
            throw Exception("Native MM8 item has multiple grid or equipment owners");
        const Item item = readItem(src, index, slot + 1, context);
        const auto &definition = context.definition(item.itemId);
        const InventoryItemGeometry geometry{item.itemId, definition.footprint};
        if (!staged.tryRestoreAt(index, static_cast<ItemSlot>(slot + 1), item, geometry))
            throw Exception("Native MM8 item cannot occupy its saved equipment slot");
        claimed[index] = true;
    }
    for (int index = 0; index < 138; ++index) {
        if (!src.rawItem(index).rawDword(MM8ItemDword::NUMBER) || claimed[index])
            continue;
        if (index < 126)
            throw Exception("Native MM8 nonempty ordinary orphan has no grid or equipment owner");
        // Extra unlinked records are retained below by applyMM8Inventory after complete graph preflight.
        (void) readItem(src, index, -1, context);
    }
    const NativeGraph expected = graphOf(staged, context);
    for (int cell = 0; cell < 126; ++cell)
        if (expected.grid[cell] != src.rawInventoryCell(cell))
            throw Exception("Native MM8 grid does not regenerate exactly from its anchors and definitions");
    for (int slot = 0; slot < 16; ++slot)
        if (expected.equipment[slot] != src.rawEquipmentLink(slot))
            throw Exception("Native MM8 equipment does not regenerate exactly from its owners");
    return staged;
}

void applyMM8Inventory(const MM8CharacterRecord &src, const MM8InventoryContext &context, CharacterInventory *dst) {
    CharacterInventory staged = decodeInventory(src, context);
    for (int index = 126; index < 138; ++index)
        if (src.rawItem(index).rawDword(MM8ItemDword::NUMBER) && !staged.entry(index))
            staged.stashAt(readItem(src, index, -1, context), index);
    for (int index = 0; index < 138; ++index) {
        Item &empty = staged._records[index].item;
        if (empty.itemId == ITEM_NULL) {
            empty.mm8RawRecord = src.rawItem(index);
            empty.maxCharges = empty.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES);
        }
    }
    *dst = std::move(staged);
}

void captureMM8Inventory(const CharacterInventory &src, const MM8CharacterRecord &original,
                         const MM8InventoryContext &context, MM8CharacterRecord *dst) {
    (void) decodeInventory(original, context);
    const NativeGraph graph = graphOf(src, context);
    MM8CharacterRecord staged = original;
    for (int index = 0; index < 138; ++index) {
        const Item &empty = src._records[index].item;
        if (empty.itemId != ITEM_NULL)
            continue;
        if (!empty.mm8RawRecord || empty.mm6RawRecord || empty.chestRerollSource || empty.lichJarCharacterIndex != -1 ||
            empty.mm8RawRecord->rawDword(MM8ItemDword::NUMBER))
            throw Exception("Empty MM8 inventory record has lost its current native backing");
        staged.replaceRawItem(index, *empty.mm8RawRecord);
    }
    for (const auto entry : src.entries()) {
        MM8ItemRecord item = captureMM8ItemFields(*entry, context.definition(entry->itemId).fields);
        if (entry.zone() == INVENTORY_ZONE_EQUIPMENT)
            item.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(entry.slot()));
        staged.replaceRawItem(entry.index(), item);
    }
    for (int cell = 0; cell < 126; ++cell)
        staged.setRawInventoryCell(cell, graph.grid[cell]);
    for (int slot = 0; slot < 16; ++slot)
        staged.setRawEquipmentLink(slot, graph.equipment[slot]);
    // Confirm generated links, item bodies and scalar semantics before publishing any destination bytes.
    (void) decodeInventory(staged, context);
    *dst = std::move(staged);
}
