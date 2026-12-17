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
 * Stages all138 native records over the126-cell backpack and sixteen equipment links. Extra positive records can
 * retain a validated grid/equipment owner or an explicit unlinked reserve owner. Ordinary new-item allocation stays
 * bounded to records0..125, independently of imported physical links. Ordinary orphan, duplicate, marker and invalid
 * body/footprint references refuse atomically. Native unlinked extras never receive an invented visible position.
 */
void applyMM8Inventory(const MM8CharacterRecord &src, const MM8InventoryContext &context, CharacterInventory *dst);

/**
 * Captures every mutable native record over copied backing, including unlinked extras and their reset metadata.
 * Raw bytes follow moves/transfers. Both ordinary and extra empty slots retain current source-backed null bytes.
 * No creation/transformation without matching item backing. Any refusal leaves dst and sources unchanged.
 */
void captureMM8Inventory(const CharacterInventory &src, const MM8CharacterRecord &original,
                         const MM8InventoryContext &context, MM8CharacterRecord *dst);
