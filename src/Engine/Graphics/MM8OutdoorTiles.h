#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "Engine/Data/SoundEnums.h"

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

/**
 * @offset 0x48001D
 *
 * Picks the footstep for the terrain tile under an MM8 party. MM8-Rel.exe also samples a shore tile's pixels for water
 * or swamp steps, but only when it renders in software.
 *
 * @param tileTable                     Index of the tile table the map picks, see `outdoorTileTable`.
 * @param tileId                        Global id of the tile under the party, see `outdoorTileId`.
 * @param tileset                       Tileset of that tile as its tile table stores it.
 * @param isRunning                     Whether the party runs.
 * @return                              Footstep sound for that tile.
 */
inline SoundId walkSound(int tileTable, int tileId, int tileset, bool isRunning) {
    const auto step = [isRunning](SoundId walk, SoundId run) { return isRunning ? run : walk; };
    if (tileId < 90)
        return step(SOUND_WalkDirt, SOUND_RunDirt); // MM8-Rel.exe 0x47FE36 reads every local tile below 90 as tile 0.

    switch (tileset) {
    case 0:
    case 8:
        return step(SOUND_WalkGrass, SOUND_RunGrass);
    case 1:
    case 6:
        return step(SOUND_WalkBadlands, SOUND_RunBadlands);
    case 2:
        return tileTable == 2 ? step(SOUND_WalkWater, SOUND_RunWater) : step(SOUND_WalkDesert, SOUND_RunDesert);
    case 3:
        return tileTable == 0 ? step(SOUND_WalkCooledLava, SOUND_RunCooledLava) : step(SOUND_WalkWater, SOUND_RunWater);
    case 5:
        return step(SOUND_WalkWater, SOUND_RunWater);
    case 7:
        return step(SOUND_WalkSwamp, SOUND_RunSwamp);
    case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17:
    case 22: case 23: case 24: case 25: case 26: case 27:
        return step(SOUND_WalkRoad, SOUND_RunRoad);
    default:
        return step(SOUND_WalkGround, SOUND_RunGround);
    }
}

} // namespace mm8
