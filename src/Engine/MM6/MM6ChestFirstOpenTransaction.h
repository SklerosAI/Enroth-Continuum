#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>

#include "Engine/MM6/MM6ChestRuntimeProjection.h"
#include "Engine/MM6/MM6BoundedItemProjection.h"
#include "Engine/MM6/MM6RawHeldCursorOwner.h"

namespace mm6 {

enum class ChestInteractionAction {
    OpenOnly,
    TakeGridItem,
    PlaceHeldGridItem
};

struct ChestFirstOpenInput {
    GameTitle title = GameTitle::MM7;
    ChestRecord record = {};
    int chestIndex = -1;
    std::span<const std::uint8_t> dchest;
    std::uint32_t lcgState = 0;
    ChestIconLookup iconLookup;
    ChestInteractionAction action = ChestInteractionAction::OpenOnly;
    ChestOverflow overflow = ChestOverflow::Hidden;
    int page = 0; // Chest page that `gridPoint` is on.
    Pointi gridPoint;
    Item heldItem;
    int partyGold = 0;
    // The original MM6 gold-share/hireling result is not yet proved. The
    // caller must provide the exact nonnegative net credit for gold pickup.
    std::optional<int> netGoldCredit;
    bool questItemsFirst = false;
};

struct ChestFirstOpenResult {
    ChestRecord record = {};
    std::uint32_t nextLcgState = 0;
    Item heldItem;
    int partyGold = 0;
    int grossGold = 0;
    bool placed = false;
    bool itemTaken = false;
};

// Detached first-open plus one grid pickup. All chest, RNG, held-item and gold
// updates are staged in a returned value. The caller must atomically publish
// it with its active-map sidecar and title state; this function does not touch
// live owners. The trap check follows placement and is the caller's, see
// `stageChestOpenOwner`.
inline std::optional<ChestFirstOpenResult> stageChestFirstOpenInteraction(
    const ChestFirstOpenInput &input) {
    if (input.title != GameTitle::MM6 || input.chestIndex < 0 || input.chestIndex >= 20 ||
        input.partyGold < 0 || !chestTypeLayout(input.title, readChest16(input.record, 0), input.dchest))
        return std::nullopt;

    ChestFirstOpenResult result;
    result.record = input.record;
    result.nextLcgState = input.lcgState;
    result.heldItem = input.heldItem;
    result.partyGold = input.partyGold;
    if (!(readChest16(result.record, 2) & 2u)) {
        const auto placed = stageFirstChestRecordPlacement(input.title, result.record, input.dchest,
                                                           result.nextLcgState, input.iconLookup, input.overflow, input.questItemsFirst);
        if (!placed)
            return std::nullopt;
        result.record = placed->record;
        unmarkPlacedChestArtifacts(result.record);
        result.nextLcgState = placed->nextRngState;
        result.placed = true;
    }

    auto projection = stageChestRuntimeProjection(input.title, result.record, input.chestIndex);
    if (!projection)
        return std::nullopt;
    if (input.action == ChestInteractionAction::OpenOnly)
        return result;
    if (input.action == ChestInteractionAction::PlaceHeldGridItem) {
        if (!input.heldItem.mm6RawRecord || input.heldItem.itemId == ITEM_NULL || input.page < 0 || input.netGoldCredit ||
            !Recti(0, 0, 9, 9).contains(Recti(input.gridPoint, input.heldItem.inventorySize())))
            return std::nullopt;
        auto item = stageBoundedItem(*input.heldItem.mm6RawRecord, *pItemTable, input.title);
        if (!item)
            return std::nullopt;
        setBoundedItem(*item, input.heldItem);
        auto raw = captureBoundedItem(*item, *pItemTable, input.title);
        if (!raw)
            return std::nullopt;
        Item placed = input.heldItem;
        placed.mm6RawRecord = *raw;
        placed.chestRerollSource = 0;
        InventoryEntry added;
        if (input.page == 0) {
            added = projection->chest.inventory.tryAdd(input.gridPoint, placed);
        } else {
            for (int y = input.gridPoint.y; y < input.gridPoint.y + placed.inventorySize().h; ++y)
                for (int x = input.gridPoint.x; x < input.gridPoint.x + placed.inventorySize().w; ++x)
                    if (chestPageEntry(projection->chest, input.page, {x, y}))
                        return std::nullopt;
            added = projection->chest.inventory.tryStash(placed);
            if (added) {
                projection->chest.mm6Pages.push_back({input.page, added.index(), input.gridPoint.y * 9 + input.gridPoint.x});
                std::ranges::sort(projection->chest.mm6Pages, {}, &ChestPageItem::page);
            }
        }
        if (!added)
            return std::nullopt;
        // The moved item brings its complete native record. Unused bytes of other slots stay in the sidecar.
        std::copy(raw->begin(), raw->end(), projection->wireSidecar.begin() + 4 + added.index() * 28);
        const auto changed = stageChestRuntimeRecord(input.title, *projection);
        if (!changed || !stageChestRuntimeProjection(input.title, *changed, input.chestIndex))
            return std::nullopt;
        result.record = *changed;
        result.heldItem.Reset();
        return result;
    }
    if (input.action != ChestInteractionAction::TakeGridItem ||
        input.gridPoint.x < 0 || input.gridPoint.x >= 9 ||
        input.gridPoint.y < 0 || input.gridPoint.y >= 9 ||
        input.heldItem.itemId != ITEM_NULL)
        return std::nullopt;

    InventoryEntry entry = chestPageEntry(projection->chest, input.page, input.gridPoint);
    if (!entry)
        return std::nullopt;
    const Item taken = projection->chest.inventory.take(entry);
    const int id = std::to_underlying(taken.itemId);
    if (id >= 197 && id <= 199) {
        if (taken.goldAmount <= 0 || !input.netGoldCredit || *input.netGoldCredit < 0 ||
            *input.netGoldCredit > std::numeric_limits<int>::max() - result.partyGold)
            return std::nullopt;
        result.grossGold = taken.goldAmount;
        result.partyGold += *input.netGoldCredit;
    } else {
        if (input.netGoldCredit)
            return std::nullopt;
        result.heldItem = taken;
    }
    const auto changed = stageChestRuntimeRecord(input.title, *projection);
    if (!changed)
        return std::nullopt;
    result.record = *changed;
    result.itemTaken = true;
    return result;
}

struct ChestCursorPickupCandidate {
    ChestFirstOpenResult chest;
    RawHeldCursorOwner cursor;
};

// Join the existing open/pickup candidate to the exact 28-byte MM6 cursor
// authority. Gold requires a separate credit transaction; an occupied cursor
// and any item lacking its original raw record reject before either owner is
// published. This remains detached from live Party, UI and map-sidecar owners.
inline std::optional<ChestCursorPickupCandidate> stageChestCursorPickup(
    const ChestFirstOpenInput &source, const RawHeldCursorOwner &cursor) {
    if (source.title != GameTitle::MM6 || source.heldItem.itemId != ITEM_NULL ||
        source.netGoldCredit || !validRawHeldCursorOwner(cursor, source.title) ||
        cursor.record.itemNumberRaw())
        return std::nullopt;
    ChestFirstOpenInput input = source;
    input.action = ChestInteractionAction::TakeGridItem;
    const auto picked = stageChestFirstOpenInteraction(input);
    if (!picked || !picked->itemTaken || picked->heldItem.itemId == ITEM_NULL ||
        picked->heldItem.isGold() || !picked->heldItem.mm6RawRecord ||
        picked->partyGold != source.partyGold)
        return std::nullopt;
    auto stagedCursor = stageRawHeldCursorSet(cursor, *picked->heldItem.mm6RawRecord,
                                               source.title);
    if (!stagedCursor || stagedCursor->record.itemNumberRaw() !=
                             static_cast<std::uint32_t>(std::to_underlying(picked->heldItem.itemId)))
        return std::nullopt;
    return ChestCursorPickupCandidate{*picked, *stagedCursor};
}

}  // namespace mm6
