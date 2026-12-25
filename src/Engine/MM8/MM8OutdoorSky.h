#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "Core/Time/Time.h"

#include "Engine/MapEnums.h"
#include "Engine/MM8/MM8Executable.h"

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

namespace mm8 {

/**
 * @param exe                           MM8-Rel.exe.
 * @param index                         Index into the sky name table at 0x4FE130.
 * @return                              Sky bitmap name.
 */
inline std::string nativeSkyName(const Executable &exe, std::uint32_t index) {
    const std::optional<std::string> name = exe.string(exe.u32(0x4FE130 + 4 * index));
    if (!name)
        throw Exception("MM8 sky name {} is not in MM8-Rel.exe", index);
    return *name;
}

/**
 * @offset 0x47FD2E
 *
 * Picks the sky bitmap an MM8 outdoor map shows when it loads. The sky name in the `.odm` base map plays no part in it.
 *
 * @param exe                           MM8-Rel.exe.
 * @param map                           Loaded MM8 outdoor map.
 * @param endgameSeen                   Whether quest bit 228, "You have seen the Endgame movie", is set.
 * @param lastVisit                     When the party last left the map, zero before the first visit.
 * @param savedSky                      Sky the map showed on that visit.
 * @param dayOfMonth                    Current zero-based day of the month.
 * @param rng                           Random engine that rolls a new sky on a new day.
 * @return                              Sky bitmap name.
 */
inline std::string outdoorSky(const Executable &exe, MapId map, bool endgameSeen, Time lastVisit, const std::string &savedSky,
                              int dayOfMonth, RandomEngine *rng) {
    std::uint32_t sky = 0; // plansky3.
    bool changesDaily = false;
    switch (std::to_underlying(map)) { // MM8-Rel.exe 0x47FDC0.
    case 1:
        sky = endgameSeen ? 0 : 4; // plansky3 or sunsetclouds.
        break;
    case 4:
        break; // Ironsand Desert keeps plansky3 every day.
    case 6:
        sky = 3; // stormclds.
        break;
    case 11:
        sky = 4; // sunsetclouds.
        break;
    case 2: case 3: case 5: case 7: case 8: case 9: case 10: case 12: case 13: case 14: case 15:
        changesDaily = true;
        break;
    default:
        break;
    }

    if (!lastVisit)
        return nativeSkyName(exe, sky);
    if (lastVisit.toDays() % 28 == dayOfMonth)
        return savedSky; // GrayFace's FixSkyBitmap. MM8-Rel.exe 0x47FD74 shows the first-visit sky again.
    if (!changesDaily)
        return nativeSkyName(exe, sky);

    const bool cloudy = rng->random(100) < 20;
    const std::uint32_t table = cloudy ? 0x4FE168 : 0x4FE160; // Dwords that index the sky name table.
    const std::uint32_t count = exe.u32(cloudy ? 0x4FE18C : 0x4FE188);
    return nativeSkyName(exe, exe.u32(table + 4 * rng->random(count)));
}

} // namespace mm8
