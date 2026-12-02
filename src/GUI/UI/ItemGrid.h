#pragma once

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"
#include "Engine/GameTitle.h"
#include "Engine/Objects/Item.h"

/** Native MM8 draw loop 0x41AA44..0x41AA54 uses x=6+32*column, y=32+32*row. */
constexpr Pointi characterInventoryGridOrigin(GameTitle title) {
    return title == GameTitle::MM8 ? Pointi(6, 32) : Pointi(14, 17);
}

constexpr Recti characterInventoryGridRect(GameTitle title) {
    return Recti(characterInventoryGridOrigin(title), Sizei(32 * 14, 32 * 9));
}

/**
 * @brief Calculate offsets for placing items in inventory grid.
 *
 * Inventory grid have 32x32 pixels cells. Items don't exactly fit into the grid, but are slightly smaller or larger.
 * The function calculates offsets for the item to be centered. Calculations are the same for height and width.
 *
 * @param dimension                     Width or height of the item.
 * @return                              Offset in pixels.
 */
int itemOffset(int dimension);

/**
 * @param mousePos                      Mouse position.
 * @param inventoryTopLeft              Top left position of the inventory grid.
 * @param heldItem						The Item the player is holding (if exists).
 *                                      If there is an item here, the mouse position is adjusted to snap to the center 
 *										of the grid cell rather than the edge. 
 *										If not, ItemId = ITEM_NULL, then the mouse position will not be adjusted
 *										for items.
 * @return                              Inventory grid position, in grid coordinates. Might be out of grid if the mouse
 *                                      position is out of grid.
 */
Pointi mapToInventoryGrid(Pointi mousePos, Pointi inventoryTopLeft, Item *heldItem = nullptr);

Pointi mapFromInventoryGrid(Pointi gridPos, Pointi inventoryTopLeft);
