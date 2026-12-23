#include "MM8TravelRules.h"

#include <cstdint>
#include <initializer_list>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

namespace mm8 {

static constexpr std::uint32_t routeTableAddress = 0x502D98;
static constexpr std::uint32_t routeRowSize = 32;
static constexpr std::uint32_t houseRouteTableAddress = 0x5030B8;
static constexpr std::uint32_t townPortalTableAddress = 0x4FEA98;
static constexpr std::uint32_t townPortalRowSize = 20;
static constexpr std::uint32_t townPortalIconXAddress = 0x503B48;
static constexpr std::uint32_t townPortalIconYAddress = 0x503B54;
static constexpr std::uint32_t borderDestinationAddress = 0x4FE960;
static constexpr std::uint32_t borderDaysAddress = 0x4FE994;
static constexpr std::uint32_t borderArrivalAddress = 0x4FE9C8;

/**
 * Addresses of the `mov dx, imm16` instructions with which the Town Portal click handler loads each town's quest bit.
 */
static constexpr std::array<std::uint32_t, kTownPortalTownCount> townPortalQuestBitCode = {0x431BD8, 0x431BD2, 0x431BCC, 0x431BC6, 0x431BC0, 0x431BBA};

/**
 * Instructions of the departure code at `0x4B761B` that compare the house's 2DEvents type with 27, take the discount
 * off the base fare for that type, load the base fare, and multiply by the price multiplier at offset 0x20 of the
 * house's 2DEvents row.
 */
static constexpr std::uint32_t fareTypeCode = 0x4B763E;
static constexpr std::uint32_t fareDiscountCode = 0x4B764A;
static constexpr std::uint32_t fareBaseCode = 0x4B764D;
static constexpr std::uint32_t fareMultiplierCode = 0x4B7658;
static constexpr int stableHouseType = 27;
static constexpr int priceMultiplierOffset = 0x20;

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

static void checkCode(const Executable &exe, std::uint32_t address, std::initializer_list<int> bytes) {
    for (int byte : bytes)
        if (exe.u8(address++) != byte)
            throw Exception("'{}' doesn't hold the transport fare code at 0x{:X}", exe.displayPath(), address - 1);
}

static int signedImmediate(const Executable &exe, std::uint32_t address) {
    return static_cast<std::int8_t>(exe.u8(address));
}

TravelRules decodeTravelRules(const Executable &exe) {
    TravelRules result;

    for (int map = 0; map < kBorderMapCount; ++map) {
        for (int direction = 0; direction < kBorderDirectionCount; ++direction) {
            const int offset = map * kBorderDirectionCount + direction;
            auto &border = result.borders[map][direction];
            border.map = checkedValue(exe, exe.u8(borderDestinationAddress + offset), borderDestinationAddress + offset, 0, kBorderMapCount);
            border.travelDays = exe.u8(borderDaysAddress + offset);
            border.arrival = checkedValue(exe, exe.u8(borderArrivalAddress + offset), borderArrivalAddress + offset, 0, 4);
        }
    }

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
        destination.map = town == 0 && acceptanceRed("portal-graph") ? 15 : checkedMap(exe, exe.i16(row + 16), row + 16);
        destination.questBit = townPortalQuestBit(exe, town);
        destination.iconPos = Pointi(exe.i16(townPortalIconXAddress + 2 * town), exe.i16(townPortalIconYAddress + 2 * town));
    }

    checkCode(exe, fareTypeCode, {0x66, 0x83, 0xB8});
    checkedValue(exe, exe.u8(fareTypeCode + 7), fareTypeCode + 7, stableHouseType, stableHouseType);
    checkCode(exe, fareDiscountCode, {0x83, 0xE1});
    checkCode(exe, fareBaseCode, {0x83, 0xC1});
    checkCode(exe, fareMultiplierCode, {0xD8, 0x88});
    const std::int32_t houses = exe.i32(fareTypeCode + 3);
    checkedValue(exe, exe.i32(fareMultiplierCode + 2) - houses, fareMultiplierCode + 2, priceMultiplierOffset, priceMultiplierOffset);
    result.boatFare = checkedValue(exe, signedImmediate(exe, fareBaseCode + 2), fareBaseCode + 2, 1, 127);
    result.stableFare = checkedValue(exe, result.boatFare + signedImmediate(exe, fareDiscountCode + 2), fareDiscountCode + 2, 1, 127);

    return result;
}

const TravelRules &travelRules() {
    static const TravelRules rules = decodeTravelRules(executable());
    return rules;
}

const BorderRoute *borderRoute(const TravelRules &rules, std::string_view map, int partyX, int partyY) {
    if (map.size() != 9 || !ascii::noCaseEquals(map.substr(0, 3), "out") || !ascii::noCaseEquals(map.substr(5), ".odm") ||
        map[3] < '0' || map[3] > '9' || map[4] < '0' || map[4] > '9')
        return nullptr;
    const int index = 10 * (map[3] - '0') + map[4] - '0' - 1;
    if (index < 0 || index >= kBorderMapCount)
        return nullptr;
    int direction;
    if (partyX < -kBorderAxisLimit)
        direction = 3;
    else if (partyX > kBorderAxisLimit)
        direction = 2;
    else if (partyY < -kBorderAxisLimit)
        direction = 1;
    else if (partyY > kBorderAxisLimit)
        direction = 0;
    else
        return nullptr;
    const auto &route = rules.borders[index][direction];
    return route.map ? &route : nullptr;
}

} // namespace mm8
