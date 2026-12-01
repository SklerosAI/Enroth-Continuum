#pragma once

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/ItemEnums.h"

struct Item;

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
