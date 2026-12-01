#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"

#include "Utility/Exception.h"

static std::unique_ptr<Party> sourceParty() {
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    source->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 49, 7, 12, 28});
    source->playing_time = Time::fromHours(9);
    return source;
}

UNIT_TEST(MM8CapturePreparation, RoundsPositionsAndTruncatesEveryVelocityAxisWithoutChangingTheSource) {
    auto source = sourceParty();
    source->pos = Vec3f(-1.5f, -0.5f, 0.5f);
    source->velocity = Vec3f(-1.9f, -0.5f, 1.9f);
    source->floor_face_id = 177;
    source->setActiveCharacterIndex(4);
    auto prepared = prepareMM8CaptureCoordinates(*source);
    EXPECT_EQ(prepared->pos, Vec3f(-2, -1, 1));
    EXPECT_EQ(prepared->velocity, Vec3f(-1, 0, 1));
    EXPECT_EQ(source->pos, Vec3f(-1.5f, -0.5f, 0.5f));
    EXPECT_EQ(source->velocity, Vec3f(-1.9f, -0.5f, 1.9f));
    EXPECT_EQ(prepared->floor_face_id, 177); // Geometry validation is a separate owner, never an implicit rebind.
    EXPECT_EQ(prepared->activeCharacterIndex(), 4);
    EXPECT_EQ(prepared->pCharacters.rosterIdAt(4), 28u);
    EXPECT_EQ(captureMM8PartyGlobals(*prepared).position, (std::array<int64_t, 3>{-2, -1, 1}));
    auto again = prepareMM8CaptureCoordinates(*prepared);
    EXPECT_EQ(again->pos, prepared->pos);
    EXPECT_EQ(again->velocity, prepared->velocity);
    EXPECT_EQ(source->activeCharacterIndex(), 4);
}

UNIT_TEST(MM8CapturePreparation, HalfwayAndAdjacentFloatValuesFollowTheSaveBoundaryPolicy) {
    auto source = sourceParty();
    struct Case { float value; float position; float velocity; };
    const std::array cases = {
        Case{-1.5f, -2, -1}, Case{-0.5f, -1, 0}, Case{0.5f, 1, 0}, Case{1.5f, 2, 1},
        Case{std::nextafter(0.5f, 0.0f), 0, 0}, Case{std::nextafter(-0.5f, 0.0f), 0, 0},
        Case{std::nextafter(1.0f, 0.0f), 1, 0}, Case{std::nextafter(-1.0f, 0.0f), -1, 0},
        Case{-0.0f, 0, 0}, Case{0.0f, 0, 0},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(c.value);
        source->pos = Vec3f(c.value, c.value, c.value);
        source->velocity = source->pos;
        auto prepared = prepareMM8CaptureCoordinates(*source);
        EXPECT_EQ(prepared->pos, Vec3f(c.position, c.position, c.position));
        EXPECT_EQ(prepared->velocity, Vec3f(c.velocity, c.velocity, c.velocity));
        EXPECT_EQ(std::bit_cast<uint32_t>(source->pos.x), std::bit_cast<uint32_t>(c.value));
    }
}

UNIT_TEST(MM8CapturePreparation, Signed32BoundariesAreCheckedBeforeConversion) {
    auto source = sourceParty();
    const float high = std::nextafter(2147483648.0f, 0.0f);
    source->pos = Vec3f(-2147483648.0f, high, 16777216.0f);
    source->velocity = source->pos;
    auto prepared = prepareMM8CaptureCoordinates(*source);
    EXPECT_EQ(prepared->pos, source->pos);
    EXPECT_EQ(prepared->velocity, source->velocity);
    for (float invalid : {2147483648.0f, std::nextafter(-2147483648.0f, -std::numeric_limits<float>::infinity()),
                          std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                          std::numeric_limits<float>::quiet_NaN()}) {
        SCOPED_TRACE(invalid);
        source->pos = Vec3f(1, 2, invalid);
        EXPECT_THROW(prepareMM8CaptureCoordinates(*source), Exception);
        EXPECT_EQ(std::bit_cast<uint32_t>(source->pos.z), std::bit_cast<uint32_t>(invalid));
        source->pos = Vec3f(1, 2, 3);
        source->velocity = Vec3f(1, invalid, 3);
        EXPECT_THROW(prepareMM8CaptureCoordinates(*source), Exception);
    }
}

UNIT_TEST(MM8CapturePreparation, IncludesInactiveBeaconsAndRefusesLateFailureWithoutPublishing) {
    auto source = sourceParty();
    for (size_t roster = 0; roster < 50; ++roster) {
        LloydBeacon beacon;
        beacon.uBeaconTime = Time::fromHours(12);
        beacon._partyPos = Vec3f(roster + 0.5f, -1.5f, 2.9f);
        beacon._partyViewYaw = -123;
        beacon.unknown = 65535;
        source->pCharacters.rosterAt(roster).vBeacons[4] = beacon;
    }
    source->pos = Vec3f(1.5f, 2.5f, 3.5f);
    auto prepared = prepareMM8CaptureCoordinates(*source);
    for (size_t roster = 0; roster < 50; ++roster) {
        const auto &beacon = prepared->pCharacters.rosterAt(roster).vBeacons[4];
        ASSERT_TRUE(beacon.has_value());
        EXPECT_EQ(beacon->_partyPos, Vec3f(roster + 1, -2, 3));
        EXPECT_EQ(beacon->unknown, 65535);
        EXPECT_EQ(beacon->_partyViewYaw, -123);
        EXPECT_EQ(source->pCharacters.rosterAt(roster).vBeacons[4]->_partyPos, Vec3f(roster + 0.5f, -1.5f, 2.9f));
    }
    source->pCharacters.rosterAt(48).vBeacons[4]->_partyPos.z = std::numeric_limits<float>::infinity();
    const Party *retained = prepared.get();
    EXPECT_THROW(prepared = prepareMM8CaptureCoordinates(*source), Exception);
    EXPECT_EQ(prepared.get(), retained);
    EXPECT_EQ(prepared->pos, Vec3f(2, 3, 4));
    EXPECT_EQ(source->pos, Vec3f(1.5f, 2.5f, 3.5f));
    EXPECT_TRUE(std::isinf(source->pCharacters.rosterAt(48).vBeacons[4]->_partyPos.z));
}

UNIT_TEST(MM8CapturePreparation, ForeignAndEmptyPartiesCannotBePreparedAsNativeMM8) {
    auto source = std::make_unique<Party>();
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        source->pCharacters.configureForTitle(title);
        EXPECT_THROW(prepareMM8CaptureCoordinates(*source), Exception);
    }
    source->pCharacters.configureForTitle(GameTitle::MM8);
    source->pCharacters.setActiveRosterIds({});
    EXPECT_THROW(prepareMM8CaptureCoordinates(*source), Exception);
}

UNIT_TEST(MM8CapturePreparation, IncludesInactiveCustomBeaconsAndCustomOnlyOccupancyWithoutPublishingLateFailure) {
    auto source = sourceParty();
    std::array<Character, 3> bodies;
    std::array<MM8ForkCharacterBinding, 3> bindings;
    const std::array<uint8_t, 3> paid = {0, 1, 0};
    for (size_t i = 0; i < bodies.size(); ++i) {
        bodies[i].classType = CLASS_MM8_KNIGHT;
        bindings[i] = {"test:extra-" + std::to_string(i), "test:definition", 1, 50 + i};
        LloydBeacon beacon;
        beacon.uBeaconTime = Time::fromHours(12);
        beacon._partyPos = Vec3f(i + 0.5f, -1.5f, 2.9f);
        bodies[i].vBeacons[4] = beacon;
    }
    source->pCharacters = source->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
    source->pCharacters.setActiveRosterIds(std::array<size_t, 1>{50});
    auto prepared = prepareMM8CaptureCoordinates(*source);
    EXPECT_EQ(prepared->pCharacters.rosterSize(), 53);
    EXPECT_EQ(prepared->pCharacters.rosterIdAt(0), 50);
    EXPECT_TRUE(prepared->pCharacters.mm8FirstHirePaid(51));
    for (size_t i = 0; i < bodies.size(); ++i) {
        EXPECT_EQ(prepared->pCharacters.rosterAt(50 + i).vBeacons[4]->_partyPos, Vec3f(i + 1, -2, 3));
        EXPECT_EQ(source->pCharacters.rosterAt(50 + i).vBeacons[4]->_partyPos, Vec3f(i + 0.5f, -1.5f, 2.9f));
    }
    source->pCharacters.rosterAt(52).vBeacons[4]->_partyPos.z = std::numeric_limits<float>::infinity();
    const auto retained = prepared.get();
    EXPECT_THROW(prepared = prepareMM8CaptureCoordinates(*source), Exception);
    EXPECT_EQ(prepared.get(), retained);
    EXPECT_EQ(prepared->pCharacters.rosterAt(52).vBeacons[4]->_partyPos.z, 3);
    EXPECT_TRUE(std::isinf(source->pCharacters.rosterAt(52).vBeacons[4]->_partyPos.z));
}
