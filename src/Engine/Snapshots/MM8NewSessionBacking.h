#pragma once

#include "Engine/GameTitle.h"

#include "MM8PartyHeader.h"
#include "MM8PartyRecord.h"

/**
 * Explicit NEW-session reset-phase backing, not a captured or playable Party. The caller supplies all nine
 * retained current/default header fields; the fresh native opaque words must be 25 and 0. Native reset clears
 * exactly the suffix after those first 44 bytes, then seeds occupied roster [0] and four unused -1 slots.
 *
 * Current roster fields, generated items, resources, globals and other new-game writes still need composition.
 * Never use this factory to replace imported backing or repair missing item provenance during capture.
 * No globals, RNG, resource loading, new-game replay or save admission occurs here.
 */
MM8PartyRecord makeMM8NewSessionBacking(GameTitle title, const MM8PartyHeader &retainedHeader);
