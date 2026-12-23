#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "Engine/MM6/MM6ChestBaseItemPicker.h"
#include "Engine/MM6/MM6ChestGridWire.h"

namespace mm6 {

/**
 * What happens to chest items that don't fit the grid.
 */
enum class ChestOverflow {
    Hidden, // MM6.exe places the items once, in slot order, and never shows an item that didn't fit.
    Paged   // GrayFace's FixChestsByReorder and FixChestsByCompacting, and what still has no room goes on later pages.
};

// A detached view of the original 4,204-byte chest: four header bytes,
// 140 28-byte item slots, then 140 signed 16-bit grid cells. Only the fields
// needed by the original placement pass are represented here.
struct ChestPlacementItem {
    int itemId = 0;
    int iconWidth = 0;
    int iconHeight = 0;
    int currentCharges = 0;
    int value = 0; // Gold value, orders the items for `ChestOverflow::Paged`.
};

struct ChestPlacementInput {
    GameTitle title = GameTitle::MM7;
    int width = 0;
    int height = 0;
    std::uint16_t flags = 0;
    std::uint32_t rngState = 0;
    std::array<ChestPlacementItem, 140> items = {};
    std::array<std::int16_t, 140> grid = {};
    ChestOverflow overflow = ChestOverflow::Hidden;
    bool questItemsFirst = false;
};

struct ChestPlacementResult {
    std::uint16_t flags = 0;
    std::uint32_t nextRngState = 0;
    int drawsConsumed = 0;
    int placedCount = 0;
    int unplacedCount = 0;
    std::array<ChestPlacementItem, 140> items = {};
    std::array<std::int16_t, 140> grid = {};
    std::vector<ChestPageItem> pages; // Items on later pages, for `ChestOverflow::Paged`.
};

namespace detail {

inline bool validChestPlacementInput(const ChestPlacementInput &input) {
    if (input.title != GameTitle::MM6 || input.width <= 0 || input.height <= 0 ||
        input.width > 140 || input.height > 140 || input.width * input.height > 140)
        return false;
    for (const ChestPlacementItem &item : input.items) {
        if (item.itemId < 0 || item.itemId > 580 || item.currentCharges < 0)
            return false;
        if (item.itemId != 0 && (item.iconWidth <= 0 || item.iconHeight <= 0 ||
                                 item.iconWidth > 4096 || item.iconHeight > 4096))
            return false;
    }
    return true;
}

struct ChestLayout {
    std::array<std::int16_t, 140> grid = {};
    std::vector<int> placed; // Item slots in placement order.
};

/**
 * Puts each item into the first cell of `cells` where it fits, as MM6.exe's fit and place helpers at 0x41de90 and
 * 0x41e210 do. Wand charges are left to the caller.
 *
 * @param input                         Chest dimensions and items.
 * @param grid                          Grid to start from.
 * @param order                         Item slots, in the order to place them.
 * @param cells                         Grid cells, in the order to try them.
 * @return                              The grid with the items, and the slots that got a cell.
 */
inline ChestLayout layOutChestItems(const ChestPlacementInput &input, const std::array<std::int16_t, 140> &grid,
                                    const std::vector<int> &order, const std::vector<int> &cells) {
    ChestLayout result;
    result.grid = grid;
    for (int itemIndex : order) {
        const ChestPlacementItem &item = input.items[itemIndex];
        // The original clamps the icon dimensions to 14 pixels, then uses
        // (pixels - 14) / 32 + 1 for each footprint axis.
        const int itemWidth = (std::max(item.iconWidth, 14) - 14) / 32 + 1;
        const int itemHeight = (std::max(item.iconHeight, 14) - 14) / 32 + 1;
        auto fits = [&](int cell) {
            const int x = cell % input.width;
            const int y = cell / input.width;
            if (x + itemWidth > input.width || y + itemHeight > input.height)
                return false;
            for (int dy = 0; dy < itemHeight; ++dy)
                for (int dx = 0; dx < itemWidth; ++dx)
                    if (result.grid[cell + dy * input.width + dx] != 0)
                        return false;
            return true;
        };
        const auto anchor = std::ranges::find_if(cells, fits);
        if (anchor == cells.end())
            continue;  // The original leaves this item slot occupied but ungridded.
        for (int dy = 0; dy < itemHeight; ++dy)
            for (int dx = 0; dx < itemWidth; ++dx)
                result.grid[*anchor + dy * input.width + dx] = static_cast<std::int16_t>(-1 - *anchor);
        result.grid[*anchor] = static_cast<std::int16_t>(itemIndex + 1);
        result.placed.push_back(itemIndex);
    }
    return result;
}

/**
 * @param itemId                        Chest item.
 * @return                              Whether the item is in the artifact, quest item and message scroll part of
 *                                      MM6's `items.txt`, which starts at 400.
 */
inline bool isChestQuestItem(int itemId) {
    return itemId >= 400;
}

/**
 * @param input                         Chest items.
 * @param slots                         Occupied item slots.
 * @return                              The slots with artifacts and quest items first, then by value, most valuable
 *                                      first. Equal items keep their slot order.
 */
inline std::vector<int> mostValuableChestItemsFirst(const ChestPlacementInput &input, std::vector<int> slots) {
    std::ranges::stable_sort(slots, std::greater(), [&](int slot) {
        return std::pair(isChestQuestItem(input.items[slot].itemId), input.items[slot].value);
    });
    return slots;
}

/**
 * @param input                         Chest items.
 * @param layout                        Laid out chest.
 * @return                              Whether every quest item in the chest has a cell in `layout`.
 */
inline bool placesEveryQuestItem(const ChestPlacementInput &input, const ChestLayout &layout) {
    for (int slot = 0; slot < 140; ++slot)
        if (isChestQuestItem(input.items[slot].itemId) && !std::ranges::contains(layout.placed, slot))
            return false;
    return true;
}

/**
 * @param input                         Chest items.
 * @param slots                         Item slots, in the order MM6.exe lays them out.
 * @return                              Every quest item slot of the chest in slot order, then the rest of `slots`.
 */
inline std::vector<int> questChestItemsFirst(const ChestPlacementInput &input, const std::vector<int> &slots) {
    std::vector<int> result;
    for (int slot = 0; slot < 140; ++slot)
        if (isChestQuestItem(input.items[slot].itemId))
            result.push_back(slot);
    for (int slot : slots)
        if (!isChestQuestItem(input.items[slot].itemId))
            result.push_back(slot);
    return result;
}

inline std::vector<int> chestCellsInRowOrder(int area) {
    std::vector<int> result(area);
    for (int cell = 0; cell < area; ++cell)
        result[cell] = cell;
    return result;
}

/**
 * Gives each placed wand that has no charges 10 to 30, as MM6.exe's place helper at 0x41e210 does.
 *
 * @param placed                        Placed item slots, in placement order.
 * @param[out] result                   Items, chest random state and draw count to update.
 */
inline void chargeChestWands(const std::vector<int> &placed, ChestPlacementResult *result) {
    for (int itemIndex : placed) {
        ChestPlacementItem &item = result->items[itemIndex];
        if (item.itemId >= 135 && item.itemId <= 159 && item.currentCharges == 0) {
            ++result->drawsConsumed;
            item.currentCharges = 10 + nextChestRandom15(result->nextRngState) % 21;
        }
    }
}

/**
 * Lays out items on the pages after the first, each page filled in row order, most valuable items first.
 *
 * @param input                         Chest dimensions and items.
 * @param slots                         Item slots that have no room on the first page.
 * @return                              The items on later pages, in page order. What doesn't fit in the chest record's
 *                                      grid cells past the first page stays hidden.
 */
inline std::vector<ChestPageItem> layOutChestPages(const ChestPlacementInput &input, const std::vector<int> &slots) {
    const int area = input.width * input.height;
    const std::vector<int> order = mostValuableChestItemsFirst(input, slots);
    std::vector<int> remaining = order;
    std::vector<ChestPageItem> result;
    for (int page = 1; !remaining.empty(); ++page) {
        const ChestLayout layout = layOutChestItems(input, {}, remaining, chestCellsInRowOrder(area));
        if (layout.placed.empty())
            break; // An item larger than the chest has no page.
        for (int cell = 0; cell < area; ++cell)
            if (layout.grid[cell] > 0)
                result.push_back({page, layout.grid[cell] - 1, cell});
        std::erase_if(remaining, [&](int slot) { return std::ranges::contains(layout.placed, slot); });
    }
    std::ranges::sort(result, std::less(), [&](const ChestPageItem &item) {
        return std::pair(item.page, std::ranges::find(order, item.slot) - order.begin());
    });
    if (result.size() > CHEST_GRID_CELLS - area)
        result.resize(CHEST_GRID_CELLS - area);
    return result;
}

}  // namespace detail

// Model only first-time placement into an empty grid. Existing-grid replay,
// icon lookup, chest-type dimensions and the live load/save transaction remain
// deliberately outside this contract. With `ChestOverflow::Paged`, a chest
// whose items don't all fit the original pass is laid out again, most valuable
// items first, and compacted into rows when that shows more of the valuable
// items. The original pass's random draws stay the same. Whatever still has no
// room goes on later pages.
inline std::optional<ChestPlacementResult> placeChestItemsDetached(const ChestPlacementInput &input) {
    if (!detail::validChestPlacementInput(input) || (input.flags & 2u))
        return std::nullopt;
    const int area = input.width * input.height;
    for (std::int16_t cell : input.grid)
        if (cell != 0)
            return std::nullopt;

    ChestPlacementResult result;
    result.items = input.items;
    result.flags = input.flags;
    result.nextRngState = input.rngState;

    std::array<std::uint8_t, 144> shuffledCells = {};
    for (int index = 0; index < area; ++index) {
        int position;
        do {
            if (result.drawsConsumed >= 1'000'000)
                return std::nullopt;
            ++result.drawsConsumed;
            position = nextChestRandom15(result.nextRngState) & 255;
        } while (position >= area);
        // The original stores index zero into its zero-initialized buffer, so
        // that first entry still appears vacant to this occupancy check.
        while (shuffledCells[position])
            position = (position + 1) % area;
        shuffledCells[position] = static_cast<std::uint8_t>(index);
    }
    const std::vector<int> shuffledOrder(shuffledCells.begin(), shuffledCells.begin() + area);

    std::vector<int> slots;
    for (int itemIndex = 0; itemIndex < area; ++itemIndex)
        if (input.items[itemIndex].itemId != 0)
            slots.push_back(itemIndex);
    if (input.questItemsFirst)
        slots = detail::questChestItemsFirst(input, slots);
    detail::ChestLayout layout = detail::layOutChestItems(input, input.grid, slots, shuffledOrder);
    if (!input.questItemsFirst && !detail::placesEveryQuestItem(input, layout)) {
        slots = detail::questChestItemsFirst(input, slots);
        layout = detail::layOutChestItems(input, input.grid, slots, shuffledOrder);
    }
    if (input.overflow == ChestOverflow::Paged && layout.placed.size() < slots.size()) {
        const std::vector<int> order = detail::mostValuableChestItemsFirst(input, slots);
        layout = detail::layOutChestItems(input, input.grid, order, shuffledOrder);
        const detail::ChestLayout compact = detail::layOutChestItems(input, input.grid, order, detail::chestCellsInRowOrder(area));
        auto placedMask = [&](const detail::ChestLayout &candidate) {
            std::vector<bool> result;
            for (int itemIndex : order)
                result.push_back(std::ranges::contains(candidate.placed, itemIndex));
            return result;
        };
        if (placedMask(compact) > placedMask(layout))
            layout = compact;
    }

    std::vector<int> placed = layout.placed;
    int itemCount = slots.size();
    if (input.overflow == ChestOverflow::Paged) {
        std::vector<int> leftovers;
        for (int itemIndex = 0; itemIndex < 140; ++itemIndex)
            if (input.items[itemIndex].itemId != 0 && !std::ranges::contains(layout.placed, itemIndex))
                leftovers.push_back(itemIndex);
        itemCount = layout.placed.size() + leftovers.size();
        result.pages = detail::layOutChestPages(input, leftovers);
        for (const ChestPageItem &item : result.pages)
            placed.push_back(item.slot);
    }

    detail::chargeChestWands(placed, &result);
    result.grid = layout.grid;
    result.placedCount = placed.size();
    result.unplacedCount = itemCount - placed.size();
    result.flags |= 2u;
    return result;
}

}  // namespace mm6
