#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8SpriteCarrier.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8PartyRecord patternedRecord(unsigned int seed = 3) {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 255);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static MM8PartyContinuation runtimeFields() {
    MM8PartyContinuation fields;
    fields.yaw = INT32_MIN;
    fields.pitch = INT32_MAX;
    fields.velocity = {INT32_MIN, 16777216, -123};
    fields.stableFlightZ = INT32_MAX;
    fields.standingFacet = INT32_MIN; // Raw-only: no base-map context is supplied to this bridge.
    fields.hazardDeadlineTicks = INT32_MIN;
    fields.fallStartZ = INT32_MIN;
    fields.flying = 1;
    fields.partyFlags = UINT32_MAX & ~0x800u;
    fields.carriedSpriteIndex = INT32_MIN;
    for (size_t i = 0; i < fields.artifacts.size(); ++i)
        fields.artifacts[i] = i % 2;
    fields.lastRegenerationTicks = Time::fromHours(8).ticks();
    for (size_t i = 0; i < fields.banTicks.size(); ++i)
        fields.banTicks[i] = static_cast<int64_t>(i) * 100 - 200;
    fields.banTicks[0] = INT64_MIN; // Unrepresented native row0 is deliberately unsupported as a runtime clock.
    for (size_t i = 0; i < fields.counterTicks.size(); ++i)
        fields.counterTicks[i] = i * 100;
    for (size_t i = 0; i < fields.historyTicks.size(); ++i)
        fields.historyTicks[i] = i * 200;
    for (size_t i = 0; i < fields.specialDateTicks.size(); ++i)
        fields.specialDateTicks[i] = i * 300;
    return fields;
}

static MM8PartyRecord fixture() {
    MM8PartyRecord result = patternedRecord();
    replaceMM8PartyContinuation(runtimeFields(), &result);
    return result;
}

static std::unique_ptr<Party> detachedParty() {
    auto result = std::make_unique<Party>();
    result->pCharacters.configureForTitle(GameTitle::MM8);
    result->playing_time = Time::fromHours(9);
    return result;
}

static MM8PartyRecord capture(const Party &party, const MM8PartyRecord &backing) {
    MM8PartyRecord result = backing;
    captureMM8PartyContinuation(party, backing, &result);
    return result;
}

UNIT_TEST(MM8PartyContinuation, ArbitraryNativeBitsAndFullWidthClockArraysRoundTrip) {
    for (unsigned int seed = 0; seed < 4; ++seed) {
        MM8PartyRecord record = patternedRecord(seed);
        const MM8PartyRecord retained = record;
        const std::string before = bytesOf(record);
        const auto fields = readMM8PartyContinuation(record);
        replaceMM8PartyContinuation(fields, &record);
        EXPECT_EQ(bytesOf(record), before);
        EXPECT_EQ(bytesOf(retained), before);
    }
    MM8PartyRecord record = patternedRecord();
    auto fields = readMM8PartyContinuation(record);
    fields.lastRegenerationTicks = INT64_MIN;
    fields.banTicks.front() = INT64_MIN;
    fields.banTicks.back() = INT64_MAX;
    fields.counterTicks.front() = -1;
    fields.counterTicks.back() = INT64_MIN;
    fields.historyTicks.front() = INT64_MAX;
    fields.historyTicks.back() = -1;
    fields.specialDateTicks.front() = INT64_MIN;
    fields.specialDateTicks.back() = INT64_MAX;
    replaceMM8PartyContinuation(fields, &record);
    EXPECT_EQ(readMM8PartyContinuation(record), fields);
}

UNIT_TEST(MM8PartyContinuation, IndependentOffsetLedgerReplacesOnlyAuditedBytes) {
    MM8PartyRecord record = patternedRecord(11);
    const MM8PartyRecord retained = record;
    std::string expected = bytesOf(record);
    auto fields = runtimeFields();
    fields.flying = UINT32_MAX;
    fields.artifacts.fill(255);
    auto integer = [&expected](size_t offset, size_t width, uint64_t value) {
        for (size_t byte = 0; byte < width; ++byte)
            expected[offset + byte] = static_cast<char>((value >> (8 * byte)) & 255);
    };
    integer(0x6D0, 4, fields.yaw);
    integer(0x6D4, 4, fields.pitch);
    for (size_t i = 0; i < 3; ++i)
        integer(0x6F0 + 4 * i, 4, fields.velocity[i]);
    integer(0x700, 4, fields.stableFlightZ);
    integer(0x70C, 4, fields.hazardDeadlineTicks);
    integer(0x704, 4, fields.standingFacet);
    integer(0x710, 4, fields.fallStartZ);
    integer(0x714, 4, fields.flying);
    integer(0x5BBF8, 4, fields.partyFlags);
    integer(0x9E8, 4, fields.carriedSpriteIndex);
    for (size_t i = 0; i < 43; ++i)
        integer(0x7D4 + i, 1, 255);
    integer(0x34, 8, fields.lastRegenerationTicks);
    for (size_t i = 0; i < 53; ++i)
        integer(0x344 + 8 * i, 8, fields.banTicks[i]);
    for (size_t i = 0; i < 10; ++i)
        integer(0x4EC + 8 * i, 8, fields.counterTicks[i]);
    for (size_t i = 0; i < 29; ++i)
        integer(0x53C + 8 * i, 8, fields.historyTicks[i]);
    for (size_t i = 0; i < 20; ++i)
        integer(0x624 + 8 * i, 8, fields.specialDateTicks[i]);
    replaceMM8PartyContinuation(fields, &record);
    EXPECT_EQ(bytesOf(record), expected);
    EXPECT_EQ(bytesOf(retained), bytesOf(patternedRecord(11)));
}

UNIT_TEST(MM8PartyContinuation, WidenedRawFieldRefusalsPreserveCompleteBacking) {
    using Mutation = std::function<void(MM8PartyContinuation *)>;
    std::vector<Mutation> mutations;
    for (auto member : {&MM8PartyContinuation::yaw, &MM8PartyContinuation::pitch, &MM8PartyContinuation::stableFlightZ,
                       &MM8PartyContinuation::standingFacet, &MM8PartyContinuation::fallStartZ, &MM8PartyContinuation::hazardDeadlineTicks,
                       &MM8PartyContinuation::carriedSpriteIndex}) {
        mutations.push_back([member](auto *f) { f->*member = static_cast<int64_t>(INT32_MIN) - 1; });
        mutations.push_back([member](auto *f) { f->*member = static_cast<int64_t>(INT32_MAX) + 1; });
    }
    for (size_t axis = 0; axis < 3; ++axis) {
        mutations.push_back([axis](auto *f) { f->velocity[axis] = static_cast<int64_t>(INT32_MIN) - 1; });
        mutations.push_back([axis](auto *f) { f->velocity[axis] = static_cast<int64_t>(INT32_MAX) + 1; });
    }
    mutations.push_back([](auto *f) { f->flying = static_cast<uint64_t>(UINT32_MAX) + 1; });
    mutations.push_back([](auto *f) { f->partyFlags = static_cast<uint64_t>(UINT32_MAX) + 1; });
    mutations.push_back([](auto *f) { f->artifacts[42] = 256; });
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        MM8PartyRecord record = patternedRecord();
        const std::string before = bytesOf(record);
        auto fields = readMM8PartyContinuation(record);
        mutations[i](&fields);
        EXPECT_THROW(replaceMM8PartyContinuation(fields, &record), Exception);
        EXPECT_EQ(bytesOf(record), before);
    }
}

UNIT_TEST(MM8PartyContinuation, RuntimeOwnersRoundTripWithHighFlagBitsAndRawOnlyFacetPreserved) {
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    party->floor_face_id = 12345;
    party->pos = Vec3f(1, 2, 3);
    party->pCharacters.rosterAt(49).name = "separate owner";
    party->PartyTimes.bountyHuntNextGenTime[HOUSE_FIRST_TOWN_HALL] = Time::fromTicks(123);
    party->isArtifactGenerated.fill(true);
    const int epoch = gameStartingYear;
    gameStartingYear = 1168;
    applyMM8PartyContinuation(original, party.get());
    const auto captured = capture(*party, original);
    gameStartingYear = epoch;
    EXPECT_EQ(bytesOf(captured), bytesOf(original));
    EXPECT_EQ(std::bit_cast<uint32_t>(std::to_underlying(party->uFlags)), UINT32_MAX & ~0x800u);
    EXPECT_EQ(party->mm8CarriedSpriteIndex, INT32_MIN);
    EXPECT_EQ(party->floor_face_id, 12345);
    EXPECT_EQ(party->pos, Vec3f(1, 2, 3));
    EXPECT_EQ(party->pCharacters.rosterAt(49).name, "separate owner");
    EXPECT_EQ(party->PartyTimes.bountyHuntNextGenTime[HOUSE_FIRST_TOWN_HALL].ticks(), 123);
    for (bool generated : party->isArtifactGenerated)
        EXPECT_TRUE(generated);
    party->floor_face_id = -999; // Without a map context this field must remain raw-only on capture as well.
    MM8PartyRecord alias = original;
    captureMM8PartyContinuation(*party, alias, &alias);
    EXPECT_EQ(bytesOf(alias), bytesOf(original));
    EXPECT_EQ(party->PartyTimes.shopBanTimes[HOUSE_FIRST_SHOP].ticks(), -100);
}

UNIT_TEST(MM8PartyContinuation, LateRuntimeApplyRefusalsNeverPublishEarlierPoseOrClockChanges) {
    using Mutation = std::function<void(MM8PartyContinuation *)>;
    const std::vector<Mutation> mutations = {
        [](auto *f) { f->velocity[2] = 16777217; },
        [](auto *f) { f->velocity[2] = -16777217; },
        [](auto *f) { f->flying = 2; },
        [](auto *f) { f->partyFlags |= 0x800; },
        [](auto *f) { f->artifacts[42] = 2; },
        [](auto *f) { f->lastRegenerationTicks = -1; },
        [](auto *f) { f->lastRegenerationTicks = INT64_MAX; },
        [](auto *f) { f->banTicks[52] = INT64_MIN; },
        [](auto *f) { f->banTicks[52] = INT64_MAX; },
        [](auto *f) { f->counterTicks[9] = -1; },
        [](auto *f) { f->historyTicks[28] = -1; },
        [](auto *f) { f->specialDateTicks[19] = -1; },
        [](auto *f) { f->specialDateTicks[19] = INT64_MAX; },
    };
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    applyMM8PartyContinuation(original, party.get());
    party->floor_face_id = 123;
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto fields = runtimeFields();
        fields.yaw = 99;
        mutations[i](&fields);
        MM8PartyRecord invalid = original;
        replaceMM8PartyContinuation(fields, &invalid);
        EXPECT_THROW(applyMM8PartyContinuation(invalid, party.get()), Exception);
        EXPECT_EQ(bytesOf(capture(*party, original)), bytesOf(original));
        EXPECT_EQ(party->floor_face_id, 123);
    }
}

UNIT_TEST(MM8PartyContinuation, CaptureRefusesNonfiniteFractionalAndUnsafeValuesWithoutChangingOriginalOrDestination) {
    using Mutation = std::function<void(Party *)>;
    std::vector<Mutation> mutations = {
        [](Party *p) { p->bFlying = 2; },
        [](Party *p) { p->uFlags |= static_cast<PartyFlag>(0x800); },
        [](Party *p) { p->last_regenerated = Time::fromTicks(-1); },
        [](Party *p) { p->PartyTimes._s_times[19] = Time::fromTicks(INT64_MAX); },
        [](Party *p) { p->PartyTimes.HistoryEventTimes[28] = Time::fromTicks(-1); },
        [](Party *p) { p->playing_time = Time::fromTicks(INT64_MAX); },
    };
    for (float value : {0.5f, -0.5f, 2147483648.0f, -4294967296.0f,
                        std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::quiet_NaN()}) {
        mutations.push_back([value](Party *p) { p->velocity.x = value; });
        mutations.push_back([value](Party *p) { p->velocity.y = value; });
        mutations.push_back([value](Party *p) { p->velocity.z = value; });
    }
    const MM8PartyRecord original = fixture();
    const std::string before = bytesOf(original);
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto party = detachedParty();
        applyMM8PartyContinuation(original, party.get());
        mutations[i](party.get());
        MM8PartyRecord destination = patternedRecord(8);
        const std::string destinationBefore = bytesOf(destination);
        EXPECT_THROW(captureMM8PartyContinuation(*party, original, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), destinationBefore);
        EXPECT_EQ(bytesOf(original), before);
        MM8PartyRecord alias = original;
        EXPECT_THROW(captureMM8PartyContinuation(*party, alias, &alias), Exception);
        EXPECT_EQ(bytesOf(alias), before);
    }
}

UNIT_TEST(MM8PartyContinuation, RegenerationCountEndpointsEpochCapacityAndNegativeBanDeltaAreChecked) {
    const MM8PartyRecord original = fixture();
    constexpr int64_t interval = Duration::fromMinutes(5).ticks();
    for (int64_t count : {static_cast<int64_t>(INT32_MIN), static_cast<int64_t>(INT32_MAX)}) {
        auto fields = runtimeFields();
        fields.banTicks.fill(0);
        fields.lastRegenerationTicks = count < 0 ? -count * interval : 0;
        auto party = detachedParty();
        party->playing_time = Time::fromTicks(count > 0 ? count * interval : 0);
        MM8PartyRecord boundary = original;
        replaceMM8PartyContinuation(fields, &boundary);
        applyMM8PartyContinuation(boundary, party.get());
        EXPECT_EQ(bytesOf(capture(*party, boundary)), bytesOf(boundary));
        if (count < 0)
            fields.lastRegenerationTicks += interval;
        else
            party->playing_time += Duration::fromMinutes(5);
        MM8PartyRecord invalid = boundary;
        replaceMM8PartyContinuation(fields, &invalid);
        EXPECT_THROW(applyMM8PartyContinuation(invalid, party.get()), Exception);
    }
    auto fields = runtimeFields();
    auto party = detachedParty();
    applyMM8PartyContinuation(original, party.get());
    // Individual Time ticks fit signed civil days, but adding the explicit1172 epoch does not.
    fields.specialDateTicks[19] = Time::fromDays(INT32_MAX).ticks();
    MM8PartyRecord invalid = original;
    replaceMM8PartyContinuation(fields, &invalid);
    EXPECT_THROW(applyMM8PartyContinuation(invalid, party.get()), Exception);
    // Both ban and playing timestamps fit individually; their negative difference does not fit signed days.
    fields = runtimeFields();
    fields.banTicks[52] = Time::fromDays(INT32_MIN).ticks() - 1;
    party->playing_time = Time::fromDays(1);
    replaceMM8PartyContinuation(fields, &invalid);
    EXPECT_THROW(applyMM8PartyContinuation(invalid, party.get()), Exception);
    EXPECT_EQ(bytesOf(capture(*party, original)), bytesOf(original));
}

UNIT_TEST(MM8PartyContinuation, WrongTitleRefusesBothBridgesWithoutChangingState) {
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    party->pCharacters.configureForTitle(GameTitle::MM7);
    party->_viewYaw = 123;
    EXPECT_THROW(applyMM8PartyContinuation(original, party.get()), Exception);
    EXPECT_EQ(party->_viewYaw, 123);
    MM8PartyRecord destination = original;
    EXPECT_THROW(captureMM8PartyContinuation(*party, original, &destination), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
}

UNIT_TEST(MM8PartyContinuation, InactiveCarriedSpriteIndexRetainsSignedBitsAndActiveCarrierRefuses) {
    auto party = detachedParty();
    EXPECT_EQ(party->mm8CarriedSpriteIndex, 0); // Actual full reset seed, independent of the death sentinel.
    MM8PartyRecord record = fixture();
    for (int64_t index : {int64_t{INT32_MIN}, int64_t{-1}, int64_t{0}, int64_t{INT32_MAX}}) {
        auto fields = runtimeFields();
        fields.carriedSpriteIndex = index;
        replaceMM8PartyContinuation(fields, &record);
        applyMM8PartyContinuation(record, party.get());
        EXPECT_EQ(party->mm8CarriedSpriteIndex, index);
        EXPECT_EQ(readMM8PartyContinuation(capture(*party, record)).carriedSpriteIndex, index);
    }
    const auto before = bytesOf(capture(*party, record));
    auto active = readMM8PartyContinuation(record);
    active.partyFlags |= 0x800;
    replaceMM8PartyContinuation(active, &record); // Raw-only representation remains lossless.
    EXPECT_EQ(readMM8PartyContinuation(record), active);
    EXPECT_THROW(applyMM8PartyContinuation(record, party.get()), Exception);
    EXPECT_EQ(bytesOf(capture(*party, fixture())), before);
}

UNIT_TEST(MM8PartyContinuation, CompleteCarrierContextAdmitsOnlyItsExactCurrentMapIndexAndType) {
    auto party = detachedParty();
    auto fields = runtimeFields();
    fields.partyFlags |= 0x800;
    fields.carriedSpriteIndex = 2;
    auto raw = fixture();
    replaceMM8PartyContinuation(fields, &raw);
    MM8MapEntityBindings definitions;
    definitions.objects.resize(2);
    definitions.frames.resize(1);
    definitions.npcCount = 551;
    definitions.uniqueNameCount = 1;
    definitions.objects[1].spriteId = 570;
    const MM8MapEntityContext resources(GameTitle::MM8, definitions);
    std::vector<SpriteObject_MM7> sprites(3);
    sprites[2].spriteId = 570;
    sprites[2].objectDescId = 1;
    const MM8SpriteCarrierContext context("out02.odm", fields.partyFlags, fields.carriedSpriteIndex, sprites, resources);
    EXPECT_THROW(applyMM8PartyContinuation(raw, party.get()), Exception); // Partial default remains closed.
    EXPECT_NO_THROW(applyMM8PartyContinuation(raw, party.get(), &context));
    EXPECT_EQ(party->mm8CarriedSpriteIndex, 2);
    auto captured = raw;
    captureMM8PartyContinuation(*party, raw, &captured, &context);
    EXPECT_EQ(bytesOf(captured), bytesOf(raw));
    EXPECT_NO_THROW(context.requireMap("OUT02.ODM"));
    EXPECT_THROW(context.requireMap("out01.odm"), Exception);
    const std::string before = bytesOf(captured);
    party->mm8CarriedSpriteIndex = 1;
    EXPECT_THROW(captureMM8PartyContinuation(*party, raw, &captured, &context), Exception);
    EXPECT_EQ(bytesOf(captured), before);
    for (int index : {-1, 0, 1, 3})
        EXPECT_THROW(MM8SpriteCarrierContext("out02.odm", fields.partyFlags, index, sprites, resources), Exception);
    sprites[2].objectDescId = 0;
    EXPECT_THROW(MM8SpriteCarrierContext("out02.odm", fields.partyFlags, 2, sprites, resources), Exception);
    sprites[2].objectDescId = 1;
    sprites[2].spriteId = 571;
    EXPECT_THROW(MM8SpriteCarrierContext("out02.odm", fields.partyFlags, 2, sprites, resources), Exception);
    EXPECT_NO_THROW(MM8SpriteCarrierContext("out02.odm", 0, INT32_MIN, {}, resources));
}
