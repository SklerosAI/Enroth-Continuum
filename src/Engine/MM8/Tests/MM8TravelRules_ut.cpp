#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8TravelRules.h"

#include "Utility/Exception.h"
#include "Utility/System/Path.h"

static constexpr std::uint32_t kSectionAddress = 0x431000;
static constexpr std::uint32_t kSectionSize = 0x504000 - kSectionAddress;

struct TravelImage {
    std::string data = std::string(kSectionSize, '\0');

    TravelImage() {
        for (int route = 0; route < mm8::kTransportRouteCount; route++)
            at(0x502D98 + 32 * route) = 1;
        for (int i = 0; i < mm8::kTransportHouseCount * mm8::kTransportChoiceCount; i++)
            at(0x5030B8 + i) = static_cast<char>(mm8::kNoTransportRoute);
        for (int town = 0; town < mm8::kTownPortalTownCount; town++)
            at(0x4FEA98 + 20 * town + 16) = 1;
        for (std::uint32_t code : {0x431BBA, 0x431BC0, 0x431BC6, 0x431BCC, 0x431BD2, 0x431BD8}) {
            at(code) = '\x66';
            at(code + 1) = '\xBA';
            at(code + 2) = 1;
        }
        putBytes(0x4B763E, {0x66, 0x83, 0xB8, 0x70, 0x56, 0x5A, 0x00, 0x1B});
        putBytes(0x4B764A, {0x83, 0xE1, 0xE7});
        putBytes(0x4B764D, {0x83, 0xC1, 0x32});
        putBytes(0x4B7658, {0xD8, 0x88, 0x90, 0x56, 0x5A, 0x00});
    }

    void putBytes(std::uint32_t address, std::initializer_list<int> bytes) {
        for (int byte : bytes)
            at(address++) = static_cast<char>(byte);
    }

    char &at(std::uint32_t address) {
        return data[address - kSectionAddress];
    }

    template<class T>
    void put(std::uint32_t address, T value) {
        std::memcpy(&at(address), &value, sizeof(T));
    }

    [[nodiscard]] mm8::TravelRules decode() const {
        return mm8::decodeTravelRules(mm8::Executable(
            makeSyntheticPe(0x38A317B0, 0xC1D000, kSectionAddress, Blob::fromString(data), kSectionSize).withDisplayPath("test/MM8-Rel.exe")));
    }
};

UNIT_TEST(MM8TravelRules, DecodesFields) {
    // MM8 reads a route's map, weekdays, travel days, arrival and quest bit, and a town's arrival, map, bit and icon.
    TravelImage image;
    const std::uint32_t route = 0x502D98 + 32 * 7;
    image.at(route) = 9;
    image.at(route + 1 + 3) = 1;
    image.at(route + 8) = 4;
    image.put<std::int32_t>(route + 12, -100);
    image.put<std::int32_t>(route + 16, 200);
    image.put<std::int32_t>(route + 20, -300);
    image.put<std::int32_t>(route + 24, 1536);
    image.put<std::int32_t>(route + 28, 223);
    image.at(0x5030B8 + 4 * 9 + 2) = 7;
    const std::uint32_t town = 0x4FEA98 + 20 * 4;
    image.put<std::int32_t>(town, 11);
    image.put<std::int32_t>(town + 4, -12);
    image.put<std::int32_t>(town + 8, 13);
    image.put<std::int16_t>(town + 12, 512);
    image.put<std::int16_t>(town + 14, -20);
    image.put<std::int16_t>(town + 16, 35);
    image.put<std::int16_t>(0x431BC0 + 2, 182);
    image.put<std::int16_t>(0x503B48 + 2 * 4, 444);
    image.put<std::int16_t>(0x503B54 + 2 * 4, 127);

    const mm8::TravelRules rules = image.decode();
    EXPECT_EQ(rules.routes[7].map, 9);
    EXPECT_EQ(rules.routes[7].days, (std::array<bool, 7>{false, false, false, true, false, false, false}));
    EXPECT_EQ(rules.routes[7].travelDays, 4);
    EXPECT_EQ(rules.routes[7].pos, Vec3i(-100, 200, -300));
    EXPECT_EQ(rules.routes[7].yaw, 1536);
    EXPECT_EQ(rules.routes[7].questBit, 223);
    EXPECT_EQ(rules.houseRoutes[9], (std::array<int, 4>{255, 255, 7, 255}));
    EXPECT_EQ(rules.townPortal[4].pos, Vec3i(11, -12, 13));
    EXPECT_EQ(rules.townPortal[4].yaw, 512);
    EXPECT_EQ(rules.townPortal[4].pitch, -20);
    EXPECT_EQ(rules.townPortal[4].map, 35);
    EXPECT_EQ(rules.townPortal[4].questBit, 182);
    EXPECT_EQ(rules.townPortal[4].iconPos, Pointi(444, 127));
    EXPECT_EQ(rules.stableFare, 25);
    EXPECT_EQ(rules.boatFare, 50);
}

UNIT_TEST(MM8TravelRules, DecodesBorderColumnsAndRejectsInvalidDestinationsOrArrivalPoints) {
    TravelImage image;
    image.at(0x4FE960 + 4 * 3 + 2) = 7;
    image.at(0x4FE994 + 4 * 3 + 2) = 9;
    image.at(0x4FE9C8 + 4 * 3 + 2) = 2;
    const auto route = image.decode().borders[3][2];
    EXPECT_EQ(route.map, 7);
    EXPECT_EQ(route.travelDays, 9);
    EXPECT_EQ(route.arrival, 2);
    image.at(0x4FE960 + 4 * 3 + 2) = 14;
    EXPECT_THROW((void)image.decode(), Exception);
    image.at(0x4FE960 + 4 * 3 + 2) = 7;
    image.at(0x4FE9C8 + 4 * 3 + 2) = 5;
    EXPECT_THROW((void)image.decode(), Exception);
}

UNIT_TEST(MM8TravelRules, BorderSelectionUsesNativeFilenamesStrictBoundsAndCornerPrecedence) {
    mm8::TravelRules rules;
    for (int direction = 0; direction < 4; ++direction)
        rules.borders[1][direction] = {direction + 1, 5, direction + 1};
    constexpr int edge = mm8::kBorderAxisLimit;
    EXPECT_EQ(borderRoute(rules, "out02.odm", 0, edge + 1), &rules.borders[1][0]);
    EXPECT_EQ(borderRoute(rules, "OUT02.ODM", 0, -edge - 1), &rules.borders[1][1]);
    EXPECT_EQ(borderRoute(rules, "out02.odm", edge + 1, edge + 1), &rules.borders[1][2]);
    EXPECT_EQ(borderRoute(rules, "out02.odm", -edge - 1, -edge - 1), &rules.borders[1][3]);
    EXPECT_EQ(borderRoute(rules, "out02.odm", edge, -edge), nullptr);
    EXPECT_EQ(borderRoute(rules, "out01.odm", edge + 1, 0), nullptr);
    for (auto file : {"out00.odm", "out14.odm", "d02.blv", "out02.blv", "out2.odm", "outaa.odm", "abc02.odm"})
        EXPECT_EQ(borderRoute(rules, file, edge + 1, 0), nullptr);
}

UNIT_TEST(MM8TravelRules, DecodesFares) {
    // MM8 takes the fare from immediates in its departure code, so a changed immediate changes the fare.
    TravelImage image;
    image.putBytes(0x4B764A, {0x83, 0xE1, 0xF6});
    image.putBytes(0x4B764D, {0x83, 0xC1, 0x28});
    const mm8::TravelRules rules = image.decode();
    EXPECT_EQ(rules.stableFare, 30);
    EXPECT_EQ(rules.boatFare, 40);
}

UNIT_TEST(MM8TravelRules, RefusesValuesOutOfRange) {
    // A value past what MM8's travel code accepts means the table isn't where MM8-Rel.exe keeps it.
    EXPECT_NO_THROW((void) TravelImage().decode());

    TravelImage noMap;
    noMap.at(0x502D98 + 32 * 24) = 0;
    EXPECT_THROW((void) noMap.decode(), Exception);

    TravelImage dayFlag;
    dayFlag.at(0x502D98 + 32 * 3 + 7) = 2;
    EXPECT_THROW((void) dayFlag.decode(), Exception);

    TravelImage routeYaw;
    routeYaw.put<std::int32_t>(0x502D98 + 32 * 5 + 24, 2048);
    EXPECT_THROW((void) routeYaw.decode(), Exception);

    TravelImage routeQuestBit;
    routeQuestBit.put<std::int32_t>(0x502D98 + 32 * 5 + 28, 513);
    EXPECT_THROW((void) routeQuestBit.decode(), Exception);

    TravelImage houseRoute;
    houseRoute.at(0x5030B8 + 4 * 19 + 3) = mm8::kTransportRouteCount;
    EXPECT_THROW((void) houseRoute.decode(), Exception);

    TravelImage townMap;
    townMap.put<std::int16_t>(0x4FEA98 + 20 * 5 + 16, 77);
    EXPECT_THROW((void) townMap.decode(), Exception);

    TravelImage townCode;
    townCode.at(0x431BBA) = '\x90';
    EXPECT_THROW((void) townCode.decode(), Exception);

    TravelImage fareType;
    fareType.at(0x4B763E + 7) = 28;
    EXPECT_THROW((void) fareType.decode(), Exception);

    TravelImage fareCode;
    fareCode.at(0x4B764D) = '\x90';
    EXPECT_THROW((void) fareCode.decode(), Exception);

    TravelImage fareMultiplier;
    fareMultiplier.at(0x4B7658 + 2) = '\x94';
    EXPECT_THROW((void) fareMultiplier.decode(), Exception);

    TravelImage freeStables;
    freeStables.putBytes(0x4B764A, {0x83, 0xE1, 0xCE});
    EXPECT_THROW((void) freeStables.decode(), Exception);

    TravelImage townQuestBit;
    townQuestBit.put<std::int16_t>(0x431BD8 + 2, 0);
    EXPECT_THROW((void) townQuestBit.decode(), Exception);
}

UNIT_TEST(MM8TravelRules, OwnedExecutable) {
    // MM8-Rel.exe holds stable and boat routes in one table, its Town Portal reaches six towns, each behind a quest bit,
    // and a stable ride costs half a boat ride.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const mm8::TravelRules rules = mm8::decodeTravelRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));

    const mm8::TransportRoute &first = rules.routes[0];
    EXPECT_EQ(first.map, 3);
    EXPECT_EQ(first.days, (std::array<bool, 7>{true, false, false, false, false, true, false}));
    EXPECT_EQ(first.travelDays, 2);
    EXPECT_EQ(first.pos, Vec3i(3894, 13136, 289));
    EXPECT_EQ(first.yaw, 1536);
    EXPECT_EQ(first.questBit, 0);

    const mm8::TransportRoute &arena = rules.routes[15];
    EXPECT_EQ(arena.map, 53);
    EXPECT_EQ(arena.days, (std::array<bool, 7>{false, false, false, false, false, false, true}));
    EXPECT_EQ(arena.travelDays, 5);
    EXPECT_EQ(arena.pos, Vec3i(3840, 2880, 193));
    EXPECT_EQ(arena.yaw, 512);
    EXPECT_EQ(arena.questBit, 0);

    const mm8::TransportRoute &regna = rules.routes[22];
    EXPECT_EQ(regna.map, 13);
    EXPECT_EQ(regna.days, (std::array<bool, 7>{false, false, false, false, false, false, true}));
    EXPECT_EQ(regna.travelDays, 8);
    EXPECT_EQ(regna.pos, Vec3i(10083, -9467, 265));
    EXPECT_EQ(regna.yaw, 1024);
    EXPECT_EQ(regna.questBit, 223);

    const mm8::TransportRoute &last = rules.routes[24];
    EXPECT_EQ(last.map, 2);
    EXPECT_EQ(last.days, (std::array<bool, 7>{false, true, false, true, false, true, false}));
    EXPECT_EQ(last.travelDays, 4);
    EXPECT_EQ(last.pos, Vec3i(8609, -15609, 265));
    EXPECT_EQ(last.yaw, 0);
    EXPECT_EQ(last.questBit, 0);

    using Choices = std::array<int, mm8::kTransportChoiceCount>;
    constexpr Choices none = {255, 255, 255, 255};
    EXPECT_EQ(rules.houseRoutes, (std::array<Choices, mm8::kTransportHouseCount>{{
        {0, 2, 3, 15}, {4, 5, 6, 7}, {8, 9, 10, 11}, {12, 13, 14, 15}, {16, 17, 18, 18}, none, none, none, none,
        {19, 19, 19, 19}, {21, 21, 22, 22}, {20, 20, 24, 24}, {23, 23, 24, 24}, {20, 20, 23, 23}, {19, 19, 21, 21}, none, none, none, none, none
    }}));

    const std::array<Vec3i, 6> townPos = {{{-8, 15447, 448}, {10296, -12283, 1}, {-1632, -1630, -2239}, {2579, -1597, 384}, {-7088, -15860, 97}, {7924, 5335, 737}}};
    const std::array<int, 6> townYaw = {512, 0, 776, 512, 0, 897};
    const std::array<int, 6> townMap = {3, 2, 35, 13, 6, 1};
    const std::array<int, 6> townQuestBit = {181, 180, 184, 183, 182, 185};
    const std::array<Pointi, 6> townIcon = {{{269, 36}, {274, 174}, {14, 298}, {204, 348}, {444, 127}, {460, 303}}};
    for (int town = 0; town < mm8::kTownPortalTownCount; town++) {
        SCOPED_TRACE(town);
        EXPECT_EQ(rules.townPortal[town].pos, townPos[town]);
        EXPECT_EQ(rules.townPortal[town].yaw, townYaw[town]);
        EXPECT_EQ(rules.townPortal[town].pitch, 0);
        EXPECT_EQ(rules.townPortal[town].map, townMap[town]);
        EXPECT_EQ(rules.townPortal[town].questBit, townQuestBit[town]);
        EXPECT_EQ(rules.townPortal[town].iconPos, townIcon[town]);
    }

    EXPECT_EQ(rules.stableFare, 25);
    EXPECT_EQ(rules.boatFare, 50);
}
