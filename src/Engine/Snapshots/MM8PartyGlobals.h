#pragma once

#include <array>
#include <cstdint>

#include "Utility/IndexedBitset.h"

struct Party;
class MM8PartyRecord;

/**
 * Partial native party field group, independent of runtime admission. Widened inputs allow checked replacement.
 * Signed time and food retain every native bit pattern; the five unsigned counters retain raw unsigned32 bits.
 * Venue bytes are raw values, not normalized booleans. Bitset indexes are the one-based native IDs.
 */
struct MM8PartyGlobals {
    int64_t playingTimeTicks = 0;
    std::array<int64_t, 3> position = {};
    int64_t food = 0;
    uint64_t gold = 0;
    uint64_t bankGold = 0;
    uint64_t deaths = 0;
    uint64_t prisonTerms = 0;
    uint64_t bountiesCollected = 0;
    uint64_t daysWithoutRest = 0;
    IndexedBitset<1, 512> questBits;
    IndexedBitset<1, 300> autonoteBits;
    std::array<uint8_t, 11> arcomageWins = {};
    int64_t fine = 0;
    int64_t totalArcomageWins = 0;
    int64_t totalArcomageLosses = 0;

    bool operator==(const MM8PartyGlobals &) const = default;
};

/** Reads only the audited group. Arbitrary other bytes, time values and raw venue bytes remain admissible here. */
MM8PartyGlobals readMM8PartyGlobals(const MM8PartyRecord &record);

/**
 * Validates native widths before replacing only this group in copied original backing. Refusal leaves record unchanged.
 * Preserves the final autonote byte's four padding bits and the five unused Arcomage storage bytes.
 */
void replaceMM8PartyGlobals(const MM8PartyGlobals &fields, MM8PartyRecord *record);

/**
 * Applies this partial group to an explicitly MM8, native50 detached Party, after checking runtime representation.
 * Requires nonnegative time safe for Time's conversions, exact float coordinates, signed-int counter capacity and
 * boolean venue bytes. Rebuilds calendar caches with MM8 epoch1172, independently of the global title/epoch.
 * No observers, cursor actions or live session publication occur. Other Party fields retain their staged values.
 */
void applyMM8PartyGlobals(const MM8PartyGlobals &fields, Party *party);

/**
 * Captures the same partial group from a native50 MM8 Party. Rejects nonfinite, fractional or out-of-range positions
 * and the same unsupported runtime values as apply. Calendar caches are derived and are not a separate input.
 * Neither runtime bridge is a complete Party/session codec or enables save admission.
 */
MM8PartyGlobals captureMM8PartyGlobals(const Party &party);
