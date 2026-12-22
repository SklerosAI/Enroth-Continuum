#pragma once

#include "Engine/MapEnums.h"

namespace mm8 {
/** Keeps a copy of the party and the map it is on, for a travel whose destination fails to load. */
void stageTravelDeparture();

void forgetTravelDeparture();

/**
 * Recovers from a map change that failed to load. Rebuilds the map a failed travel left from its parked delta and
 * puts the staged party back on it, then tells the player on the status bar. When no departure from `departureMap`
 * was staged in the current session, or the departure fails to load too, the game goes back to the Main Menu,
 * which tells the player instead.
 *
 * @param departureMap                  Map the party was on when the map change started.
 * @return                              Whether the party is back on its departure. False means the game is leaving
 *                                      for the Main Menu.
 */
bool recoverFromFailedTravel(MapId departureMap);

/** Takes the game back to the Main Menu after a map failed to load with no departure to return to. */
void abandonFailedTravel();

namespace testing {
/**
 * Arms a one-shot failure of the next map load into `map`. The failure comes after the loader has built the map and
 * placed the party, before map events run. Several maps can be armed at once.
 *
 * @param map                           Map to fail, `MAP_INVALID` disarms every map.
 */
void setDestinationLoadFailureForTest(MapId map);

/** Throws when a failure is armed for `map`, disarming it first. */
void runArmedDestinationLoadFailureForTest(MapId map);
} // namespace testing
} // namespace mm8
