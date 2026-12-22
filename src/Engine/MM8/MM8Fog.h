#pragma once

#include <cstdint>
#include <utility>

#include "Engine/MapEnums.h"
#include "Engine/MM8/MM8Executable.h"

namespace mm8 {

/**
 * Percent chances of each fog strength that an outdoor map rolls at every 3am. They add up to at most 100, and the rest
 * of the roll is clear weather.
 */
struct FogChances {
    int light = 0;
    int average = 0;
    int dense = 0;
};

/**
 * MM8-Rel.exe 0x48A92A reads the chances from the four-byte rows at 0x4FE9F8, indexed by the loaded map's mapstats row.
 * The table has rows for maps 0 to 15, which hold every outdoor map MM8 ships.
 *
 * @param exe                           MM8-Rel.exe.
 * @param map                           Loaded MM8 outdoor map.
 * @return                              The map's fog chances.
 */
inline FogChances nativeFogChances(const Executable &exe, MapId map) {
    constexpr std::uint32_t table = 0x4FE9F8;
    constexpr std::uint32_t size = 16;
    const std::uint32_t index = std::to_underlying(map);
    if (index >= size)
        return {}; // Only a modded mapstats.txt reaches past the table, which is followed by strings.
    const std::uint32_t row = table + 4 * index;
    return {exe.u8(row), exe.u8(row + 1), exe.u8(row + 2)};
}

} // namespace mm8
