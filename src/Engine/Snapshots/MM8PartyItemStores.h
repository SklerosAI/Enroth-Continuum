#pragma once

#include <array>
#include <cstdint>

#include "Engine/MM8/MM8ItemRecord.h"

struct Party;
class MM8PartyRecord;
class MM8InventoryContext;

/**
 * Physical native party item stores. Guild groups0..11 are storage groups, not twelve supported magic schools.
 * Native shop row0 has no runtime owner; house53 aliases adjacent storage and is not an independent row.
 * This large value should be heap-owned on game-control threads. No default value constitutes a native Party seed.
 */
struct MM8PartyItemStores {
    MM8ItemRecord cursor;
    std::array<std::array<MM8ItemRecord, 12>, 53> normal;
    std::array<std::array<MM8ItemRecord, 12>, 53> special;
    std::array<std::array<std::array<MM8ItemRecord, 12>, 12>, 34> guild;
    std::array<int64_t, 53> shopRefreshTicks = {};
    std::array<int64_t, 34> guildRefreshTicks = {};
};

/** Raw read/replacement preserve arbitrary leaf encodings and full signed64 deadlines, without semantic admission. */
void readMM8PartyItemStores(const MM8PartyRecord &src, MM8PartyItemStores *dst);
void replaceMM8PartyItemStores(const MM8PartyItemStores &fields, MM8PartyRecord *dst);

/**
 * Atomically projects the cursor, shops1..52 and all34x12x12 guild items to a detached MM8 Party.
 * Concrete items and backed NULL are supported; random markers refuse. Signed expired deadlines are supported
 * when time conversions and deadline-minus-playing-time fit runtime capacity. No refresh, RNG, UI or observers.
 * Other Party fields and the outer native50/custom-identity admission policy are separate owners.
 */
void applyMM8PartyItemStores(const MM8PartyRecord &src, const MM8InventoryContext &context, Party *dst);

/**
 * Captures current item-owned backing, preserving native row0 and every unrelated original byte. Missing positive
 * backing, unsupported leaf edits or unsafe deadlines refuse before publication. Original and dst may alias.
 * This partial store codec provides no live session/save admission and never creates a native Party backing.
 */
void captureMM8PartyItemStores(const Party &src, const MM8PartyRecord &original,
                             const MM8InventoryContext &context, MM8PartyRecord *dst);
