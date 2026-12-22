#pragma once

#include "Engine/MapEnums.h"

namespace mm8 {
/** Keeps a copy of the party and the map it is on, for a travel whose destination fails to load. */
void stageTravelDeparture();

void forgetTravelDeparture();

/**
 * Rebuilds the map a failed travel left from its parked delta and puts the staged party back on it, then tells
 * the player on the status bar.
 *
 * @param departureMap                  Map the party was on when the travel started.
 * @return                              Whether a departure from `departureMap` was staged in the current session.
 *                                      Nothing changes when it wasn't.
 */
bool returnToTravelDeparture(MapId departureMap);

namespace testing {
/**
 * Arms a one-shot failure of the next travel into `map`. The failure comes after the loader has built the map and
 * placed the party, before map events run.
 *
 * @param map                           Destination to fail, `MAP_INVALID` disarms.
 */
void setDestinationLoadFailureForTest(MapId map);

/** Throws when a failure is armed for `map`, disarming it first. */
void runArmedDestinationLoadFailureForTest(MapId map);
} // namespace testing
} // namespace mm8
