#pragma once

#include <cstddef>
#include <optional>

#include "Engine/Pid.h"

class PartyCharacters;
class Character;

namespace mm8 {

/**
 * Produces a world-source PID from an occupied character slot. MM8 world sources retain the roster record,
 * including after dismissal. MM6/MM7 keep their existing occupied-slot meaning. This is not a target PID.
 */
Pid worldCharacterSource(const PartyCharacters &party, size_t activeSlot);

/** MM8 party buffs retain a zero-based roster identity; legacy party buffs keep an occupied-slot identity. */
int partyBuffCasterFromActiveSlot(const PartyCharacters &party, size_t activeSlot);

/** Resolves retained party-buff provenance. Only -1 denotes an external source; other invalid identities refuse. */
Character *resolvePartyBuffCaster(PartyCharacters &party, int caster);

/** Resolves a character world source. MM8 can resolve an inactive retained roster record. */
Character &resolveWorldCharacterSource(PartyCharacters &party, Pid source);

/** Returns the current occupied slot for feedback, or no slot when the retained source is inactive. */
std::optional<size_t> activeSlotForWorldCharacterSource(const PartyCharacters &party, Pid source);

} // namespace mm8
