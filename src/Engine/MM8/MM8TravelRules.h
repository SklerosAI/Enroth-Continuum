#pragma once

#include <array>
#include <string_view>

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Vec.h"

namespace mm8 {

class Executable;

inline constexpr int kTransportRouteCount = 25;
inline constexpr int kTransportHouseCount = 20;
inline constexpr int kFirstTransportHouse = 54; // Houses 54 to 62 are stables, 63 to 73 are boats.
inline constexpr int kFirstBoatHouse = 63;
inline constexpr int kTransportChoiceCount = 4;
inline constexpr int kNoTransportRoute = 255;
inline constexpr int kTownPortalTownCount = 6;
inline constexpr int kBorderMapCount = 13;
inline constexpr int kBorderDirectionCount = 4;
inline constexpr int kBorderAxisLimit = 22528;

/** One original outdoor border, in north/south/east/west order. Map zero means no connection. */
struct BorderRoute {
    int map = 0; // Outdoor filename number, not a shared MM7 MapId.
    int travelDays = 0;
    int arrival = 0; // Native party/north/south/east/west start-point decoration, numbered 0..4.
};

/**
 * One stable or boat route from `MM8-Rel.exe`. Stables and boats share one route table.
 */
struct TransportRoute {
    int map = 0; // Row number in MM8's mapstats.txt.
    std::array<bool, 7> days = {}; // Whether the route runs, indexed by the party's day of the month modulo 7.
    int travelDays = 0; // MM8 travels at least one day, whatever this says.
    Vec3i pos;
    int yaw = 0;
    int questBit = 0; // 0 for a route that isn't gated.
};

/**
 * One Town Portal destination from `MM8-Rel.exe`.
 */
struct TownPortalTown {
    Vec3i pos;
    int yaw = 0;
    int pitch = 0;
    int map = 0; // Row number in MM8's mapstats.txt.
    int questBit = 0;
    Pointi iconPos; // Where the Town Portal book places this town's icon.
};

/**
 * MM8 travel rules from `MM8-Rel.exe`.
 */
struct TravelRules {
    std::array<std::array<BorderRoute, kBorderDirectionCount>, kBorderMapCount> borders = {};
    std::array<TransportRoute, kTransportRouteCount> routes = {};

    /**
     * Routes offered by each transport house, indexed by house id minus `kFirstTransportHouse`, then by dialogue
     * choice. `kNoTransportRoute` marks an empty choice.
     */
    std::array<std::array<int, kTransportChoiceCount>, kTransportHouseCount> houseRoutes = {};

    std::array<TownPortalTown, kTownPortalTownCount> townPortal = {};

    int stableFare = 0; // Fare of a house of type 27 before its price multiplier and the merchant discount.
    int boatFare = 0; // Fare of any other transport house, likewise.
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The outdoor border, transport and Town Portal tables.
 * @throws Exception                    When a map, day flag, direction, quest bit or route reference is out of range,
 *                                      or the Town Portal or departure code doesn't hold its quest bits or fares
 *                                      where `MM8-Rel.exe` does.
 */
TravelRules decodeTravelRules(const Executable &exe);

/** Original MM8 rules, decoded from the validated executable on first use. */
const TravelRules &travelRules();

/** Native outdoor filename and strict edge checks, with west/east taking precedence at corners. */
const BorderRoute *borderRoute(const TravelRules &rules, std::string_view map, int partyX, int partyY);

} // namespace mm8
