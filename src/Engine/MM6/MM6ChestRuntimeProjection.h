#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "Engine/MM6/MM6ChestRecordTransaction.h"
#include "Engine/MM6/MM6StandardBonusMap.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/ItemTable.h"

namespace mm6 {

static_assert(std::endian::native == std::endian::little);

/**
 * Converts the standard bonuses of a chest's items between an MM6 chest record and `Item_MM7`, both ways. They agree
 * on bonuses 1 to 13. MM6's bonus 14 is Poison Resistance, which the runtime keeps as Body resistance, while
 * `Item_MM7`'s 14 is Earth resistance, which MM6 doesn't have. So the two swap.
 *
 * @param chest                         Chest whose items to convert, in place.
 */
inline void swapChestPoisonBonuses(Chest_MM7 *chest) {
    constexpr int earth = std::to_underlying(ATTRIBUTE_RESIST_EARTH) + 1;
    constexpr int body = std::to_underlying(ATTRIBUTE_RESIST_BODY) + 1;
    static_assert(standardBonusForAttribute(ATTRIBUTE_RESIST_BODY) == earth);
    for (Item_MM7 &item : chest->items) {
        int &bonus = item.standardEnchantmentOrPotionPower;
        if ((bonus != earth && bonus != body) || item.itemId <= 0 || item.itemId > 580)
            continue;
        const ItemType type = pItemTable->items[static_cast<ItemId>(item.itemId)].type;
        if (type >= ITEM_TYPE_FIRST_NORMAL_ENCHANTABLE && type <= ITEM_TYPE_LAST_NORMAL_ENCHANTABLE) // A potion's power shares the field.
            bonus = bonus == earth ? body : earth;
    }
}

/**
 * Fills a live MM6 chest from its record fields through the shared `reconstruct`, with MM6's standard bonuses.
 *
 * @param record                        Chest's record fields, as the map holds them.
 * @param chest                         Live chest to fill.
 * @param chestIndex                    Chest's index on the map.
 */
inline void reconstructChest(Chest_MM7 record, Chest *chest, int chestIndex) {
    swapChestPoisonBonuses(&record);
    reconstruct(record, chest, tags::context<int>(chestIndex));
}

/**
 * Record fields of a live MM6 chest through the shared `snapshot`, with MM6's standard bonuses. The inverse of
 * `reconstructChest`.
 *
 * @param chest                         Live chest.
 * @param record                        Chest's record fields, as the map holds them.
 */
inline void snapshotChest(const Chest &chest, Chest_MM7 *record) {
    snapshot(chest, record);
    swapChestPoisonBonuses(record);
}

// A bounded MM6 chest grid in the MM7-shaped intermediate. The active 9x9
// area may reference only slots the current ChestInventory reconstructor can
// restore. The remaining 59 wire cells hold the later pages, see `decodeChestPages`.
inline bool validChestRuntimeGrid(GameTitle title, const Chest_MM7 &chest) {
    if (title != GameTitle::MM6 || chest.chestTypeId >= 8)
        return false;
    for (const Item_MM7 &item : chest.items)
        if (item.itemId < -7 || item.itemId > 580)
            return false;
    bool hasGrid = false;
    for (int cell = 0; cell < 140; ++cell)
        hasGrid |= chest.inventoryMatrix[cell] != 0;
    if (hasGrid && !(chest.flags & 2u))
        return false;
    for (int cell = 0; cell < 81; ++cell) {
        const int value = chest.inventoryMatrix[cell];
        if (value > 0 && (value > 81 || chest.items[value - 1].itemId <= 0))
            return false;
        if (value < 0) {
            const int anchor = -value - 1;
            if (anchor < 0 || anchor >= cell || chest.inventoryMatrix[anchor] <= 0)
                return false;
        }
    }
    return true;
}

/**
 * @param chest                         Chest whose first page is laid out in its grid.
 * @param pages                         Items on its later pages.
 * @return                              Whether every item on a later page is in the chest, on no other page, and fits
 *                                      its page next to the others.
 */
inline bool validChestPages(const Chest_MM7 &chest, const std::vector<ChestPageItem> &pages) {
    std::array<bool, 140> seen = {};
    for (int cell = 0; cell < CHEST_PAGE_CELLS; ++cell)
        if (chest.inventoryMatrix[cell] > 0)
            seen[chest.inventoryMatrix[cell] - 1] = true;
    std::vector<std::array<bool, CHEST_PAGE_CELLS>> used(pages.empty() ? 0 : pages.back().page + 1);
    for (const ChestPageItem &item : pages) {
        const int id = chest.items[item.slot].itemId;
        if (id <= 0 || id > 580 || seen[item.slot])
            return false;
        seen[item.slot] = true;
        const Sizei size = pItemTable->itemSizes[static_cast<ItemId>(id)];
        const Pointi at(item.cell % 9, item.cell / 9);
        if (at.x + size.w > 9 || at.y + size.h > 9)
            return false;
        for (int y = at.y; y < at.y + size.h; ++y) {
            for (int x = at.x; x < at.x + size.w; ++x) {
                if (used[item.page][y * 9 + x])
                    return false;
                used[item.page][y * 9 + x] = true;
            }
        }
    }
    return true;
}

/**
 * @param chest                         Live MM6 chest.
 * @param page                          Chest page, 0 for the first.
 * @param point                         Grid cell.
 * @return                              The item that covers the cell on that page, or an invalid entry.
 */
inline InventoryEntry chestPageEntry(Chest &chest, int page, Pointi point) {
    if (page == 0)
        return chest.inventory.entry(point);
    for (const ChestPageItem &item : chest.mm6Pages) {
        InventoryEntry entry = chest.inventory.entry(item.slot);
        if (item.page == page && entry && Recti(Pointi(item.cell % 9, item.cell / 9), entry->inventorySize()).contains(point))
            return entry;
    }
    return {};
}

struct ChestRuntimeProjection {
    Chest chest;
    ChestRecord wireSidecar = {};
};

// This is an opt-in stage for a resolved MM6 chest, not a map-load hook. The
// existing ChestInventory reconstructor is allowed only when it round-trips
// the active grid and the supported first 24 item bytes exactly. Each occupied
// Item also carries its complete source record for later item-value moves.
inline std::optional<ChestRuntimeProjection> stageChestRuntimeProjection(
    GameTitle title, const ChestRecord &record, int chestIndex, bool allowMarkers = false) {
    if (title != GameTitle::MM6 || chestIndex < 0 || chestIndex >= 20 || !pItemTable ||
        readChest16(record, 0) >= 8)
        return std::nullopt;
    const int type = readChest16(record, 0);
    if (chestTable[type].size != Sizei(9, 9))
        return std::nullopt;

    Chest_MM7 source{};
    source.chestTypeId = type;
    source.flags = readChest16(record, 2);
    for (int slot = 0; slot < 140; ++slot) {
        const auto bytes = std::span(record).subspan(4 + slot * 28, 28);
        std::memcpy(&source.items[slot], bytes.data(), 28);
        const int id = source.items[slot].itemId;
        if (id < (allowMarkers ? -7 : 0) || id > 580)
            return std::nullopt;
        if (id > 0) {
            const Sizei size = pItemTable->itemSizes[static_cast<ItemId>(id)];
            if (size.w <= 0 || size.h <= 0 || size.w > 9 || size.h > 9)
                return std::nullopt;
        }
    }
    const auto grid = decodeChestGridWire(title, record);
    if (!grid)
        return std::nullopt;
    source.inventoryMatrix = *grid;
    const auto pages = decodeChestPages(*grid, CHEST_PAGE_CELLS);
    if (!validChestRuntimeGrid(title, source) || !pages || !validChestPages(source, *pages))
        return std::nullopt;
    std::fill(source.inventoryMatrix.begin() + CHEST_PAGE_CELLS, source.inventoryMatrix.end(), 0);

    ChestRuntimeProjection result;
    result.wireSidecar = record;
    reconstructChest(source, &result.chest, chestIndex);
    result.chest.mm6Pages = *pages;
    Chest_MM7 replay{};
    snapshotChest(result.chest, &replay);
    if (replay.chestTypeId != source.chestTypeId || replay.flags != source.flags ||
        replay.inventoryMatrix != source.inventoryMatrix)
        return std::nullopt;
    for (int slot = 0; slot < 140; ++slot)
        if (std::memcmp(&replay.items[slot], &source.items[slot], 24) != 0)
            return std::nullopt;
    for (int slot = 0; slot < 140; ++slot) {
        if (source.items[slot].itemId <= 0)
            continue;
        InventoryEntry entry = result.chest.inventory.entry(slot);
        if (!entry)
            return std::nullopt;
        ItemRecord28 raw;
        const auto bytes = std::span(record).subspan(4 + slot * 28, 28);
        std::copy(bytes.begin(), bytes.end(), raw.begin());
        entry->mm6RawRecord = raw;
    }
    return result;
}

// Copy live supported fields onto the original 28-byte records and all 140
// grid cells. Occupied slots must still own their exact source record and
// unchanged supported fields. Bytes 24..27 stay in the sidecar: equipped-slot
// and lich-jar fields in the MM7-shaped Item cannot be assumed equivalent for
// MM6. New or modified chest items require a separate proved writer.
inline std::optional<ChestRecord> stageChestRuntimeRecord(
    GameTitle title, const ChestRuntimeProjection &projection) {
    if (title != GameTitle::MM6)
        return std::nullopt;
    Chest_MM7 live{};
    snapshotChest(projection.chest, &live);
    if (!validChestRuntimeGrid(title, live) || live.chestTypeId != readChest16(projection.wireSidecar, 0))
        return std::nullopt;
    if (std::any_of(live.inventoryMatrix.begin() + 81, live.inventoryMatrix.end(),
                    [](std::int16_t cell) { return cell != 0; }))
        return std::nullopt;
    ChestRecord result = projection.wireSidecar;
    writeChest16(result, 2, live.flags);
    for (int slot = 0; slot < 140; ++slot) {
        auto bytes = std::span(result).subspan(4 + slot * 28, 28);
        if (live.items[slot].itemId < 0 && std::memcmp(&live.items[slot], bytes.data(), 24) != 0)
            return std::nullopt;
        if (live.items[slot].itemId > 0) {
            InventoryConstEntry entry = projection.chest.inventory.entry(slot);
            if (!entry || !entry->mm6RawRecord ||
                !std::equal(bytes.begin(), bytes.end(), entry->mm6RawRecord->begin()) ||
                std::memcmp(&live.items[slot], bytes.data(), 24) != 0)
                return std::nullopt;
        }
        std::memcpy(bytes.data(), &live.items[slot], 24);
    }
    std::vector<ChestPageItem> pages;
    for (const ChestPageItem &item : projection.chest.mm6Pages)
        if (live.items[item.slot].itemId > 0)
            pages.push_back(item);
    int lastPage = 0;
    int page = 0;
    for (ChestPageItem &item : pages) {
        if (item.page != lastPage) {
            lastPage = item.page;
            ++page;
        }
        item.page = page; // A page whose items are all gone closes up.
    }
    const auto grid = encodeChestPages(live.inventoryMatrix, CHEST_PAGE_CELLS, pages);
    if (!grid)
        return std::nullopt;
    const auto encoded = encodeChestGridWire(title, result, *grid);
    if (!encoded)
        return std::nullopt;
    return encoded;
}

}  // namespace mm6
