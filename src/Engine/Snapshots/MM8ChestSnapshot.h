#pragma once

#include "Library/Geometry/Size.h"

struct Chest;
struct Chest_MM7;
class MM8InventoryContext;

/**
 * Stages a native MM8 chest using an explicit, title-owned size for its chestTypeId. The byte-compatible
 * Chest_MM7 structure is only a wire carrier: no MM7 leaf codec, repair, generation or global table is invoked.
 * All140 physical item records retain their indexes and native backing. Unplaced positives and random markers
 * remain in the existing stash. Used grid cells must regenerate exactly; unused matrix tail words stay opaque.
 * Unsupported leaves/graphs refuse before dst changes. This is not live map or session-save admission.
 */
void applyMM8Chest(const Chest_MM7 &src, Sizei nativeGridSize, const MM8InventoryContext &context, Chest *dst);

/**
 * Captures all140 current source-backed owners, including null slots, over the same runtime inventory store.
 * Body/owner/padding metadata and dormant matrix tail words are preserved. Foreign MM6 paging and missing
 * backing refuse; no source is changed and dst is published only after graph and leaf validation complete.
 */
void captureMM8Chest(const Chest &src, const MM8InventoryContext &context, Chest_MM7 *dst);
