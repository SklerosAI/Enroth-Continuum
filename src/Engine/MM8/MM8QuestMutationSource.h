#pragma once

struct Item;
class CharacterInventory;

namespace mm8 {

/** Exact runtime source equivalence, including absent/present native owners and every retained byte.
 * No item validation, title admission or mutation authority is implied, even for equal malformed sources. */
bool sameQuestItemSource(const Item &left, const Item &right) noexcept;

/** Compare complete physical storage, including vacant and beyond-capacity records and graph cells.
 * This is deliberately stronger than equality of projected native save bytes. No globals or allocations. */
bool sameQuestInventorySource(const CharacterInventory &left, const CharacterInventory &right) noexcept;

} // namespace mm8
