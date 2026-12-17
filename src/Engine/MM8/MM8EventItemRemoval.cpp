#include "MM8EventItemRemoval.h"

#include <utility>

#include "Utility/Exception.h"

namespace mm8 {
namespace {

std::optional<int> findRecord(const CharacterInventory *inventory, ItemId wanted) {
    if (!inventory || (inventory->capacity() != 126 && inventory->capacity() != 138) ||
        inventory->allocationCapacity() != 126 || inventory->gridSize() != Sizei(14, 9))
        throw Exception("MM8 event item removal requires an owned native inventory topology");
    for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 14; ++x) {
            const Pointi position(x, y);
            const auto entry = inventory->entry(position);
            if (entry && entry.geometry().topLeft() == position && entry->itemId == wanted)
                return entry.index();
        }
    static_assert(std::to_underlying(ITEM_SLOT_FIRST_VALID) == 1 && std::to_underlying(ITEM_SLOT_LAST_VALID) == 16);
    for (int slot = 1; slot <= 16; ++slot)
        if (const auto entry = inventory->entry(static_cast<ItemSlot>(slot)); entry && entry->itemId == wanted)
            return entry.index();
    return std::nullopt;
}

} // namespace

std::optional<EventItemRemoval> selectEventItemRemoval(std::span<const CharacterInventory *const> occupied,
                                                      ItemId held, ItemId wanted, int activeIndex) {
    if (wanted == ITEM_NULL)
        throw Exception("MM8 event item removal requires a non-null item identity");
    if (held == wanted)
        return EventItemRemoval{EventItemRemovalKind::HELD};
    if (activeIndex < -1 || (activeIndex >= 0 && static_cast<size_t>(activeIndex) >= occupied.size()))
        throw Exception("MM8 event item removal has an invalid active occupied index");
    if (activeIndex >= 0)
        if (const auto record = findRecord(occupied[activeIndex], wanted))
            return EventItemRemoval{EventItemRemovalKind::INVENTORY, static_cast<size_t>(activeIndex), *record};
    for (size_t slot = 0; slot < occupied.size(); ++slot)
        if (const auto record = findRecord(occupied[slot], wanted))
            return EventItemRemoval{EventItemRemovalKind::INVENTORY, slot, *record};
    return std::nullopt;
}

} // namespace mm8
