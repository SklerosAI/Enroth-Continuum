#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "Engine/Objects/Inventory.h"

namespace mm8 {

enum class EventItemRemovalKind { HELD, INVENTORY };

struct EventItemRemoval {
    EventItemRemovalKind kind;
    size_t occupiedSlot = 0;
    int recordIndex = -1;
};

/**
 * Pure native item-Subtract priority: held first, active member's grid/equipment, then occupied order.
 * Grid anchors are visited row-major and equipment in native slot order. The result borrows no item/body pointer.
 * With no active member, scan occupied inventories safely. Never emulate original adjacent-memory aliases from
 * active index zero or nonpositive raw grid links. A held match is party-owned even with no occupied recipient.
 */
std::optional<EventItemRemoval> selectEventItemRemoval(std::span<const CharacterInventory *const> occupied,
                                                      ItemId held, ItemId wanted, int activeIndex);

} // namespace mm8
