#pragma once

#include "Engine/Objects/Item.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm6 {

/**
 * MM6 GiveItem, evt opcode 41. Rolls a random item on the MM6 gameplay LCG even when a fixed ID is given, then the
 * fixed ID replaces only the item number and the rolled bonus, charges and identified flag stay. The item goes on
 * the cursor, see `holdEventItem`.
 *
 * Throws before changing anything when the roll falls outside the original generator's tables or the LCG isn't
 * restored.
 *
 * @param treasureLevel                 Treasure level 1..6.
 * @param requestedKind                 Requested item kind.
 * @param fixedId                       Item ID that replaces the rolled one, or `ITEM_NULL`.
 * @param activeIndex                   Character the event runs for, see `holdEventItem`.
 */
void giveEventItem(ItemTreasureLevel treasureLevel, RandomItemType requestedKind, ItemId fixedId, int activeIndex);

/**
 * Puts an item on the cursor the way MM6.exe 0x487750 does. A previously held item moves to the active character,
 * then to characters 0..3, and drops to the ground in front of the party when nobody has room.
 *
 * @param item                          Item to hold.
 * @param activeIndex                   Active character, or the member an event runs for while nobody is active. -1
 *                                      for nobody.
 */
void holdEventItem(const Item &item, int activeIndex);

/**
 * `holdEventItem` for the party's active character.
 *
 * @param item                          Item to hold.
 */
void holdEventItem(const Item &item);

/**
 * MM6 Add of the item variable, MM6.exe 0x441860. Holds an identified plain item, see `holdEventItem`, and marks an
 * artifact or relic 400..429 as generated, so no chest rolls it again.
 *
 * @param value                         Item ID, 1..580.
 * @param activeIndex                   Character the event runs for, see `holdEventItem`.
 */
void addEventItem(int value, int activeIndex);

} // namespace mm6
