#include "MM8ChestSnapshot.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Chest.h"

#include "Utility/Exception.h"
#include "EntitySnapshots.h"
#include "MM8InventorySnapshot.h"

static_assert(sizeof(Item_MM7) == MM8ItemRecord::byteSize);
static_assert(offsetof(Chest_MM7, items) == 4);
static_assert(offsetof(Chest_MM7, inventoryMatrix) == 4 + 140 * MM8ItemRecord::byteSize);
static_assert(std::is_nothrow_move_assignable_v<Chest>);

static int checkedCellCount(Sizei size) {
    if (size.w <= 0 || size.h <= 0 || size.w > 140 || size.h > 140 / size.w)
        throw Exception("Native MM8 chest size must fit the140-cell matrix");
    return size.w * size.h;
}

static MM8ItemRecord nativeItem(const Item_MM7 &wire) {
    return std::bit_cast<MM8ItemRecord>(wire);
}

static Item_MM7 wireItem(const MM8ItemRecord &record) {
    return std::bit_cast<Item_MM7>(record);
}

static std::array<int16_t, 140> gridOf(const ChestInventory &inventory, const MM8InventoryContext &context) {
    const Sizei size = inventory.gridSize();
    checkedCellCount(size);
    if (inventory.capacity() != 140)
        throw Exception("Native MM8 chest needs140 physical item owners");
    std::array<int16_t, 140> grid{};
    int entries = 0;
    for (const auto entry : inventory.entries()) {
        ++entries;
        if (entry.zone() == INVENTORY_ZONE_STASH)
            continue;
        if (entry.zone() != INVENTORY_ZONE_GRID || std::to_underlying(entry->itemId) <= 0)
            throw Exception("Native MM8 chest grid needs positive items with explicit footprints");
        const Recti rectangle = entry.geometry();
        const Sizei footprint = context.definition(entry->itemId).footprint;
        if (rectangle.size() != footprint || rectangle.x < 0 || rectangle.y < 0 || rectangle.w > size.w ||
            rectangle.h > size.h || rectangle.x > size.w - rectangle.w || rectangle.y > size.h - rectangle.h)
            throw Exception("Native MM8 chest item footprint disagrees with its explicit definition or grid");
        const int anchor = rectangle.y * size.w + rectangle.x;
        for (int y = rectangle.y; y < rectangle.y + rectangle.h; ++y)
            for (int x = rectangle.x; x < rectangle.x + rectangle.w; ++x) {
                const int cell = y * size.w + x;
                if (grid[cell])
                    throw Exception("Native MM8 chest item footprints overlap");
                grid[cell] = cell == anchor ? entry.index() + 1 : -(anchor + 1);
            }
    }
    if (entries != inventory.size())
        throw Exception("Native MM8 chest runtime item count is inconsistent");
    return grid;
}

void applyMM8Chest(const Chest_MM7 &src, Sizei nativeGridSize, const MM8InventoryContext &context, Chest *dst) {
    const int cells = checkedCellCount(nativeGridSize);
    Chest staged;
    staged.chestTypeId = src.chestTypeId;
    staged.flags = ChestFlags(src.flags);
    staged.inventory = ChestInventory(nativeGridSize);
    std::array<Item, 140> items;
    std::array<bool, 140> claimed{};
    for (int index = 0; index < 140; ++index)
        applyMM8WorldItem(nativeItem(src.items[index]), context, &items[index]);
    for (int cell = 0; cell < cells; ++cell) {
        const int value = src.inventoryMatrix[cell];
        if (value < -cells || value > 140)
            throw Exception("Native MM8 chest grid reference is outside its physical graph");
        if (value <= 0)
            continue;
        const int index = value - 1;
        if (claimed[index] || std::to_underlying(items[index].itemId) <= 0)
            throw Exception("Native MM8 chest grid references a duplicate, null or random-marker owner");
        const Pointi position(cell % nativeGridSize.w, cell / nativeGridSize.w);
        const Sizei footprint = context.definition(items[index].itemId).footprint;
        if (!staged.inventory.canAdd(position, footprint))
            throw Exception("Native MM8 chest item cannot occupy its saved footprint");
        staged.inventory.addAt(position, items[index], index, footprint);
        claimed[index] = true;
    }
    for (int index = 0; index < 140; ++index) {
        if (claimed[index])
            continue;
        if (items[index].itemId == ITEM_NULL) {
            staged.inventory._records[index].item = std::move(items[index]);
        } else {
            staged.inventory.stashAt(items[index], index);
        }
    }
    const auto grid = gridOf(staged.inventory, context);
    for (int cell = 0; cell < cells; ++cell)
        if (grid[cell] != src.inventoryMatrix[cell])
            throw Exception("Native MM8 chest matrix does not regenerate exactly from its item anchors");
    for (int cell = cells; cell < 140; ++cell)
        staged.inventory._grid[cell] = src.inventoryMatrix[cell];
    *dst = std::move(staged);
}

void captureMM8Chest(const Chest &src, const MM8InventoryContext &context, Chest_MM7 *dst) {
    if (!src.mm6Pages.empty())
        throw Exception("Native MM8 chest cannot capture foreign paged storage");
    const int cells = checkedCellCount(src.inventory.gridSize());
    auto grid = gridOf(src.inventory, context);
    Chest_MM7 staged{};
    staged.chestTypeId = src.chestTypeId;
    staged.flags = std::to_underlying(src.flags);
    for (int index = 0; index < 140; ++index)
        staged.items[index] = wireItem(captureMM8WorldItem(src.inventory._records[index].item, context));
    for (int cell = 0; cell < cells; ++cell)
        if (src.inventory._grid[cell] != grid[cell])
            throw Exception("Native MM8 chest runtime matrix disagrees with its item anchors");
    for (int cell = cells; cell < 140; ++cell) {
        const int value = src.inventory._grid[cell];
        if (value < INT16_MIN || value > INT16_MAX)
            throw Exception("Native MM8 chest dormant matrix word exceeds its native width");
        grid[cell] = value;
    }
    staged.inventoryMatrix = grid;
    *dst = std::move(staged);
}
