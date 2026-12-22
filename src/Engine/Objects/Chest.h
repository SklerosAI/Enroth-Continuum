#pragma once

#include <span>
#include <vector>
#include <optional>

#include "Engine/GameTitle.h"
#include "Engine/MM6/MM6ChestGridWire.h"
#include "Engine/Objects/Item.h"
#include "Engine/Pid.h"

#include "Library/Geometry/Vec.h"

#include "ChestEnums.h"
#include "Inventory.h"

struct Chest_MM7;

struct Chest {
    inline bool Initialized() const {
        return flags & CHEST_ITEMS_PLACED;
    }
    inline void SetInitialized(bool b) {
        if (b) {
            flags |= CHEST_ITEMS_PLACED;
        } else {
            flags &= ~CHEST_ITEMS_PLACED;
        }
    }
    inline bool Trapped() const { return flags & CHEST_TRAPPED; }

    static bool CanPlaceItemAt(int test_cell_position, ItemId item_id, int uChestID);
    static int FindFreeItemSlot(int uChestID);
    static int PutItemInChest(int a1, Item *a2, int uChestID);
    static void PlaceItemAt(unsigned int put_cell_pos, unsigned int uItemIdx, int uChestID);
    static void PlaceItems(int uChestID, bool rerollOnly = false);
    static bool open(int uChestID, Pid objectPid);
    static void toggleFlag(int uChestID, ChestFlag uFlag, bool bValue);
    static bool ChestUI_WritePointedObjectStatusString();
    static void OnChestLeftClick();
    static void GrabItem(bool all = false);
    static bool canReroll(int chestId);
    static bool reroll(int chestId);

    uint16_t chestTypeId = 0;
    ChestFlags flags;

    // Chest position, OE addition. Recalculated on level load in UpdateChestPositions. It's used to display
    // trap explosions in the same place regardless of which chest face was clicked.
    std::optional<Vec3f> position;

    ChestInventory inventory;

    // Items on an MM6 chest's pages after the first. The items themselves are in the inventory's stash.
    std::vector<mm6::ChestPageItem> mm6Pages;
};

void RemoveItemAtChestIndex(int index);
void GenerateItemsInChest();
void GenerateMM8ItemsInChest();
void UpdateChestPositions();

/**
 * Takes the artifacts a timed MM7 or MM8 refill throws away off the generated list when the All Artifacts mod is on:
 * those in the map's chests before the refill that the shipped chests don't hold and the party never collected.
 *
 * @param discarded                     The map's chests before the refill.
 * @param shipped                       The map's shipped chests.
 */
void releaseRefilledChestArtifacts(std::span<const Chest_MM7> discarded, std::span<const Chest_MM7> shipped);

namespace mm6 {

// Publish supported right-click identification/repair changes to both the chest and its native map record.
bool commitChestItemInspection(int chestId, int slot, const Item &inspected);

enum class ChestGenerationRoute {
    Blocked,
    InheritedMM7
};

ChestGenerationRoute chestGenerationRoute(GameTitle title);
// Detached MM6 PE-backed contract; live MM6 generation remains guarded.
std::optional<Segment<ItemTreasureLevel>> chestTreasureLevelRangeForMarker(
    int markerId, MapTreasureLevel mapTreasureLevel);
void generateChestItemsForTitle(GameTitle title);

}  // namespace mm6

namespace mm8 {

/**
 * Lays out the items of an MM8 chest that have no cell on its grid onto the pages after the first, while
 * `fix_chest_overflow` is on. Items go in record order, each into the first page and the first cell in row order where
 * it fits.
 *
 * @param chest                         MM8 chest.
 * @return                              Items on the later pages, with cells numbered in rows of the grid's width.
 */
std::vector<mm6::ChestPageItem> chestPages(const Chest &chest);

/**
 * @param chest                         MM8 chest.
 * @param page                          Shown page, 0 for the grid.
 * @param cell                          Grid cell.
 * @return                              Item that covers the cell on the page, or an empty entry.
 */
InventoryEntry chestPageEntry(Chest &chest, int page, Pointi cell);

/**
 * Takes the artifacts that a map's chests rolled, and that no one saw, off the found list. A respawn throws those
 * chests away.
 *
 * @param chests                        The map's chests before the respawn.
 */
void refundUnseenChestArtifacts(std::span<const Chest_MM7> chests);

}  // namespace mm8

extern std::vector<Chest> vChests;
