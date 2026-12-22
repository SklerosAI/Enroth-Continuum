#pragma once

#include <array>
#include <cstdint>

#include "MM8InventorySnapshot.h"

struct Item;
class CharacterInventory;
class InventoryEntry;

namespace mm8 {

/** Snapshots of the currently loaded MM8 catalogue. Refuse foreign titles, missing tables and unknown IDs. */
MM8ItemFieldContext liveItemDefinition(ItemId id);
MM8InventoryContext liveInventoryContext();

/** All eight native chest types have9x9 item geometry, independently of their presentation offsets. */
std::array<Sizei, 8> nativeChestSizes();

/** Audited generated NUMBER/flags override: encode old union, patch native words, decode the new definition. */
void rebindGeneratedItem(Item *item, ItemId id, uint32_t flagsToSet = 0);

/**
 * Explicit native NUMBER-only transform over current source backing. Does not reset or initialize other fields.
 * Callers own the native producer/transform proof and any later InitSpecial or geometry replacement.
 */
void replaceItemIdPreservingUnion(Item *item, ItemId id, uint32_t flagsToSet = 0);

/**
 * Native by-ID write into a current null owner. Retains backed null seeds, including MAX/padding and dormant words.
 * A raw-absent owner must satisfy the explicit completely neutral default-null role before receiving backing.
 * Never admits an unbacked positive item or silently resets an existing owner. Publication follows full validation.
 */
void setItemIdIntoNull(Item *item, ItemId id, uint32_t flagsToSet = 0);

/** Native material3 InitSpecial overlays only enchantment, special-enchantment and strength words, with no RNG/reset. */
void initializeSpecialItem(MM8ItemRecord *record, ItemId id);
void initializeSpecialItem(Item *item);

/** Native by-ID insertion into the first vacant physical owner, preserving its seed. No room returns an invalid entry. */
InventoryEntry addItemById(CharacterInventory *inventory, ItemId id, uint32_t flagsToSet = 0);

/** The same insertion with a copied definition, for owners that never read the loaded catalogue. */
InventoryEntry addItemById(CharacterInventory *inventory, const MM8InventoryItemDefinition &definition, uint32_t flagsToSet = 0);

} // namespace mm8
