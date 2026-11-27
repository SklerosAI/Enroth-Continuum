#include "MM8TravelRules.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr std::uint32_t routeTableAddress = 0x502D98;
static constexpr std::uint32_t routeRowSize = 32;
static constexpr std::uint32_t houseRouteTableAddress = 0x5030B8;
static constexpr std::uint32_t townPortalTableAddress = 0x4FEA98;
static constexpr std::uint32_t townPortalRowSize = 20;
static constexpr std::uint32_t townPortalIconXAddress = 0x503B48;
static constexpr std::uint32_t townPortalIconYAddress = 0x503B54;

/**
 * Addresses of the `mov dx, imm16` instructions with which the Town Portal click handler loads each town's quest bit.
 */
static constexpr std::array<std::uint32_t, kTownPortalTownCount> townPortalQuestBitCode = {0x431BD8, 0x431BD2, 0x431BCC, 0x431BC6, 0x431BC0, 0x431BBA};

static constexpr int mapStatsRowCount = 77; // Row 0 is not a map.
static constexpr int questBitCount = 512;
static constexpr int directionCount = 2048;

static int checkedValue(const Executable &exe, int value, std::uint32_t address, int min, int max) {
    if (value < min || value > max)
        throw Exception("'{}' holds {} at 0x{:X}, where its travel table allows {} to {}", exe.displayPath(), value, address, min, max);
    return value;
}

static int checkedMap(const Executable &exe, int value, std::uint32_t address) {
    return checkedValue(exe, value, address, 1, mapStatsRowCount - 1);
}

static int checkedYaw(const Executable &exe, int value, std::uint32_t address) {
    return checkedValue(exe, value, address, 0, directionCount - 1);
}

static int townPortalQuestBit(const Executable &exe, int town) {
    const std::uint32_t address = townPortalQuestBitCode[town];
    if (exe.u8(address) != 0x66 || exe.u8(address + 1) != 0xBA)
        throw Exception("'{}' doesn't test a Town Portal quest bit at 0x{:X}", exe.displayPath(), address);
    return checkedValue(exe, exe.i16(address + 2), address + 2, 1, questBitCount);
}

TravelRules decodeTravelRules(const Executable &exe) {
    TravelRules result;

    for (int i = 0; i < kTransportRouteCount; i++) {
        const std::uint32_t row = routeTableAddress + i * routeRowSize;
        TransportRoute &route = result.routes[i];
        route.map = checkedMap(exe, exe.u8(row), row);
        for (int day = 0; day < 7; day++)
            route.days[day] = checkedValue(exe, exe.u8(row + 1 + day), row + 1 + day, 0, 1) != 0;
        route.travelDays = exe.u8(row + 8);
        route.pos = Vec3i(exe.i32(row + 12), exe.i32(row + 16), exe.i32(row + 20));
        route.yaw = checkedYaw(exe, exe.i32(row + 24), row + 24);
        route.questBit = checkedValue(exe, exe.i32(row + 28), row + 28, 0, questBitCount);
    }

    for (int house = 0; house < kTransportHouseCount; house++) {
        for (int choice = 0; choice < kTransportChoiceCount; choice++) {
            const std::uint32_t address = houseRouteTableAddress + house * kTransportChoiceCount + choice;
            const int route = exe.u8(address);
            if (route >= kTransportRouteCount && route != kNoTransportRoute)
                throw Exception("'{}' holds route {} at 0x{:X}, past its {} transport routes", exe.displayPath(), route, address, kTransportRouteCount);
            result.houseRoutes[house][choice] = route;
        }
    }

    for (int town = 0; town < kTownPortalTownCount; town++) {
        const std::uint32_t row = townPortalTableAddress + town * townPortalRowSize;
        TownPortalTown &destination = result.townPortal[town];
        destination.pos = Vec3i(exe.i32(row), exe.i32(row + 4), exe.i32(row + 8));
        destination.yaw = checkedYaw(exe, exe.i16(row + 12), row + 12);
        destination.pitch = exe.i16(row + 14);
        destination.map = checkedMap(exe, exe.i16(row + 16), row + 16);
        destination.questBit = townPortalQuestBit(exe, town);
        destination.iconPos = Pointi(exe.i16(townPortalIconXAddress + 2 * town), exe.i16(townPortalIconYAddress + 2 * town));
    }

    return result;
}

} // namespace mm8
