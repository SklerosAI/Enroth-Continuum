#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Engine/GameTitle.h"

#include "Core/Time/Time.h"

#include "Library/Geometry/Vec.h"

#include "MM6SaveContainer.h"

namespace mm6 {

struct SavedBeacon {
    int character = 0;
    int slot = 0;
    std::string map;
    Time expires;
    Vec3f position;
    std::int16_t yaw = 0;
    std::int16_t pitch = 0;
    std::uint16_t unknown = 0;
    std::vector<std::uint8_t> rgba;

    bool operator==(const SavedBeacon &) const = default;
};

using SavedBeacons = std::vector<SavedBeacon>;

/**
 * @param beacons                       At most five beacons per character, ordered by character and slot, with
 *                                      92 by 68 RGBA previews.
 * @param title                         MM6 only.
 * @return                              Optional BEAC section, absent when there are no beacons.
 */
std::optional<SaveSection> encodeBeaconSection(const SavedBeacons &beacons, GameTitle title);

/**
 * @param container                     Save with at most one optional BEAC section.
 * @param title                         MM6 only.
 * @return                              Validated beacons, empty for an older save. Throws on malformed input.
 */
SavedBeacons decodeBeaconSection(const SaveContainer &container, GameTitle title);

} // namespace mm6
