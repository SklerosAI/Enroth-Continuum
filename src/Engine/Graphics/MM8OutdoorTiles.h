#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "Utility/Exception.h"

namespace mm8 {

/** The last byte of the ODM description chooses one of three independent tile tables. */
inline std::string_view outdoorTileTable(int selector) {
    constexpr std::array<std::string_view, 3> names = {"dtile.bin", "dtile2.bin", "dtile3.bin"};
    if (selector < 0 || selector >= names.size())
        throw Exception("Invalid MM8 outdoor tile table {}", selector);
    return names[selector];
}

/** MM8-Rel.exe 0x47FE7D: the fourth selector covers all bytes from 198 through 255. */
inline int outdoorTileId(const std::array<int, 4> &bases, int localId, size_t tileCount) {
    if (localId < 0 || localId > 255)
        throw Exception("Invalid MM8 outdoor local tile {}", localId);
    const int id = localId < 90 ? localId : localId >= 198 ? bases[3] + localId - 198 :
        bases[(localId - 90) / 36] + (localId - 90) % 36;
    if (id < 0 || static_cast<size_t>(id) >= tileCount)
        throw Exception("Invalid MM8 outdoor global tile {}", id);
    return id;
}

/**
 * Animated texture that MM8 draws on a water tile and under a shore tile. The values index the seven-frame animation
 * sets `HDWTR`, `HDLAV` and `HWoil`.
 */
enum class TerrainLiquid {
    TERRAIN_LIQUID_WATER = 0,
    TERRAIN_LIQUID_LAVA = 1,
    TERRAIN_LIQUID_TAR = 2,
};
using enum TerrainLiquid;

/**
 * @offset 0x48242C
 *
 * @param tileTable                     Index of the tile table the map picks, see `outdoorTileTable`.
 * @param tileset                       Tileset of the tile as its tile table stores it.
 * @return                              Animated texture for that tile.
 */
inline TerrainLiquid terrainLiquid(int tileTable, int tileset) {
    if (tileTable == 1)
        return TERRAIN_LIQUID_LAVA;
    if (tileTable == 2)
        return tileset == 3 ? TERRAIN_LIQUID_TAR : tileset == 2 ? TERRAIN_LIQUID_LAVA : TERRAIN_LIQUID_WATER;
    return tileset == 9 ? TERRAIN_LIQUID_LAVA : TERRAIN_LIQUID_WATER;
}

} // namespace mm8
