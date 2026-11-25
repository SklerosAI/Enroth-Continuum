#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

class RandomEngine;

namespace mm6 {

class Executable;

/**
 * Fog of an outdoor map, as MM6 keeps it in the map's visit block.
 */
struct OutdoorFog {
    bool foggy = false;
    int weakDistance = 0; // Fog starts to thicken here.
    int strongDistance = 0; // Fog is at its thickest from here on.

    bool operator==(const OutdoorFog &) const = default;
};

/**
 * Chances out of 100 of light, medium and dense fog for each outdoor map, read from `MM6.exe`. A row is picked by the
 * map name's fourth and fifth characters, `oute3` is column `e` and row `3`.
 */
using FogChances = std::array<std::array<std::uint8_t, 3>, 15>;

/**
 * @param exe                           `MM6.exe` to read the fog chances from.
 * @return                              The fog chances.
 */
FogChances decodeFogChances(const Executable &exe);

/**
 * @return                              Fog chances of `executable()`, decoded on first use.
 */
const FogChances &fogChances();

/**
 * Rolls the fog of an outdoor map, as MM6 does on a new day and after foot travel across a map border.
 *
 * @offset 0x47C270
 * @param chances                       Fog chances.
 * @param mapFileName                   Outdoor map file name, `oute3.odm`.
 * @param previous                      Fog before the roll, a clear day keeps its distances.
 * @param rng                           Random engine for the roll.
 * @return                              Light fog from 4096 to 8192 units, medium fog up to 4096, dense fog up to 2048,
 *                                      or no fog.
 */
OutdoorFog rollOutdoorFog(const FogChances &chances, std::string_view mapFileName, const OutdoorFog &previous, RandomEngine *rng);

/**
 * @param deltaBytes                    Decoded `.ddm` delta. Its last 56 bytes are the visit block.
 * @return                              Fog stored in the visit block, none for a map never visited.
 */
OutdoorFog mapVisitFog(std::span<const std::uint8_t> deltaBytes);

/**
 * @param[in,out] deltaBytes            Decoded `.ddm` delta.
 * @param fog                           Fog to store in its visit block. The other bits of the weather flags keep theirs.
 */
void recordMapVisitFog(std::span<std::uint8_t> deltaBytes, const OutdoorFog &fog);

} // namespace mm6
