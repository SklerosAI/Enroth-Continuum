#pragma once

#include <span>
#include <vector>

#include "Library/Geometry/Size.h"

#include "MM8ItemSnapshot.h"

class CharacterInventory;
class MM8CharacterRecord;

struct MM8InventoryItemDefinition {
    MM8ItemFieldContext fields;
    Sizei footprint;
};

/** Value-owned, validated native MM8 item definitions. No live engine, global table or borrowed lifetime. */
class MM8InventoryContext {
 public:
    explicit MM8InventoryContext(std::span<const MM8InventoryItemDefinition> definitions);
    const MM8InventoryItemDefinition &definition(ItemId itemId) const;

 private:
    std::vector<MM8InventoryItemDefinition> _definitions;
};

/**
 * Stages the complete supported ordinary inventory graph before publishing to dst. Physical indexes0..125,
 * grid14x9 and sixteen equipment links must regenerate exactly from explicit MM8 footprints. Unsupported extra
 * references, nonempty orphans and conflicting equipped body metadata refuse rather than being repaired or discarded.
 * Grid items preserve their body bytes, including previous equipment slots retained by native unequip/insertion.
 * All138 raw records remain in original backing. This is not session save/load admission.
 */
void applyMM8Inventory(const MM8CharacterRecord &src, const MM8InventoryContext &context, CharacterInventory *dst);

/**
 * Captures a mutable graph of existing source-backed items over copied original backing. Item-owned raw bytes
 * follow moves/transfers. Vacated represented records use native reset; original null bytes and extra12 stay opaque.
 * No creation/transformation without matching original item backing. Any refusal leaves dst and sources unchanged.
 */
void captureMM8Inventory(const CharacterInventory &src, const MM8CharacterRecord &original,
                         const MM8InventoryContext &context, MM8CharacterRecord *dst);
