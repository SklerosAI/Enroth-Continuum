#pragma once

#include "MM6BeaconSection.h"

struct Party;
struct MapTable;

namespace mm6 {

/**
 * @param party                         Party whose complete beacon owner is captured.
 * @param maps                          MM6 map table used to resolve canonical destinations.
 * @param title                         MM6 only.
 * @return                              Validated beacons and previews ordered by character and slot.
 */
SavedBeacons captureBeacons(const Party &party, const MapTable &maps, GameTitle title);

/**
 * @param beacons                       Validated serialized beacon owner, empty for an older save.
 * @param[in,out] detachedParty         Detached load plan whose complete beacon owner is replaced.
 * @param maps                          MM6 map table used to resolve destinations.
 * @param title                         MM6 only.
 */
void stageBeacons(const SavedBeacons &beacons, Party *detachedParty, MapTable &maps, GameTitle title);

} // namespace mm6
