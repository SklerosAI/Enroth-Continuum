#pragma once

#include <cstdint>

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/ItemEnums.h"

struct Item;
class MM8InventoryContext;

/** Explicit definition binding supplied by the MM8 item-table owner, independently of live global title state. */
struct MM8ItemFieldContext {
    ItemId itemId = ITEM_NULL;
    ItemType type = ITEM_TYPE_INVALID;
};

/**
 * Projects the audited scalar fields of one nonempty native item after checking their runtime representation.
 * Potion/gold union meanings use the supplied MM8 definition type, never MM7 numeric item ranges.
 * Original backing follows the resulting Item through copies. Body/owner/padding bytes remain uninterpreted.
 * This is not inventory graph reconstruction or permission to admit an item/session save.
 */
void applyMM8ItemFields(const MM8ItemRecord &src, const MM8ItemFieldContext &context, Item *dst);

/**
 * Captures the same fields into copied item-owned backing. Requires matching nonempty runtime/context/backing IDs
 * and neutral foreign-title fields. Creation, deletion, transformation and body-slot changes need separate owners.
 * No original backing or running state is modified on refusal. Signed expiration ticks retain every bit pattern.
 */
MM8ItemRecord captureMM8ItemFields(const Item &src, const MM8ItemFieldContext &context);

/**
 * Complete world-leaf role dispatch over explicit owned MM8 definitions. Concrete IDs1..802 use the scalar codec.
 * Raw NULL and signed random markers-7..-1 need no positive definition: only ID/MAX are projected, with all other
 * bytes opaque. Their runtime fields must remain neutral; body/owner/pad/flags/expiry are retained in backing.
 */
void applyMM8WorldItem(const MM8ItemRecord &src, const MM8InventoryContext &context, Item *dst);
MM8ItemRecord captureMM8WorldItem(const Item &src, const MM8InventoryContext &context);

/** Explicit raw-absent default NULL role. Requires a completely neutral Item, never a nonempty fallback. */
MM8ItemRecord captureMM8DefaultNullItem(const Item &src);

/**
 * Pure generated-item finalization, matching native generator zero36 initialization. Requires raw-absent fields
 * and explicit matching definition. No RNG or live producer activation; never use for imported/native-reset Items.
 */
void createMM8GeneratedItem(const Item &fields, const MM8ItemFieldContext &context, Item *dst);

/**
 * Explicit generated-ID override: capture OLD union meaning, write new NUMBER and OR flags, decode NEW meaning.
 * Does not relax imported scalar capture. Existing backing/unknown bytes survive; unsupported new unions refuse
 * before publication. Inventory placement and producer-specific InitSpecial are separate operations.
 */
void rebindMM8GeneratedItem(const Item &src, const MM8ItemFieldContext &oldDefinition,
                          const MM8ItemFieldContext &newDefinition, uint32_t flagsToSet, Item *dst);
