#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/MM8/MM8HazardRules.h"
#include "Engine/Snapshots/MM8PartyHeader.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Format.h"

static MM8PartyRecord backing() {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t index = 0; index < bytes.size(); ++index)
        bytes[index] = static_cast<char>((index * 37 + (index >> 8)) & 255);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

UNIT_TEST(MM8PartyHeader, RawHeaderRoundTripRetainsEveryBitAndEveryOtherByte) {
    auto record = std::make_unique<MM8PartyRecord>(backing());
    const std::string original = bytesOf(*record);
    replaceMM8PartyHeader(readMM8PartyHeader(*record), record.get());
    EXPECT_EQ(bytesOf(*record), original);
    auto header = readMM8PartyHeader(*record);
    header.opaqueFirst = UINT32_MAX;
    header.opaqueLast = 0x87654321;
    header.height = INT32_MIN;
    header.defaultHeight = INT32_MAX;
    header.eyeLevel = -123;
    header.defaultEyeLevel = 456;
    replaceMM8PartyHeader(header, record.get());
    EXPECT_EQ(readMM8PartyHeader(*record), header);
    EXPECT_EQ(bytesOf(*record).substr(44), original.substr(44));
}

UNIT_TEST(MM8PartyHeader, CurrentAndDefaultDimensionsHaveIndependentDetachedOwners) {
    auto record = std::make_unique<MM8PartyRecord>(backing());
    MM8PartyHeader fields;
    fields.opaqueFirst = 25;
    fields.height = 120;
    fields.defaultHeight = 192;
    fields.eyeLevel = 100;
    fields.defaultEyeLevel = 160;
    fields.radius = 37;
    fields.yawGranularity = 25;
    fields.walkSpeed = 384;
    fields.yawRotationSpeed = 90;
    fields.jumpStrength = 5;
    fields.opaqueLast = 0x12345678;
    replaceMM8PartyHeader(fields, record.get());
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->pos = Vec3f(1.5f, -2.5f, 3.5f);
    applyMM8PartyHeader(*record, party.get());
    EXPECT_EQ(party->height, 120);
    EXPECT_EQ(party->mm8DefaultHeight, 192);
    EXPECT_EQ(party->eyeLevel, 100);
    EXPECT_EQ(party->mm8DefaultEyeLevel, 160);
    EXPECT_EQ(party->pos, Vec3f(1.5f, -2.5f, 3.5f));
    const std::string original = bytesOf(*record);
    captureMM8PartyHeader(*party, *record, record.get());
    EXPECT_EQ(bytesOf(*record), original);
    party->height = 111;
    party->mm8DefaultEyeLevel = 155;
    fields.height = 111;
    fields.defaultEyeLevel = 155;
    captureMM8PartyHeader(*party, *record, record.get());
    EXPECT_EQ(readMM8PartyHeader(*record), fields);
    EXPECT_EQ(bytesOf(*record).substr(44), original.substr(44));
}

UNIT_TEST(MM8PartyHeader, WidthAndTitleRefusalsAreAtomic) {
    auto record = std::make_unique<MM8PartyRecord>(backing());
    const std::string original = bytesOf(*record);
    const std::array<int64_t MM8PartyHeader::*, 9> members = {
        &MM8PartyHeader::height, &MM8PartyHeader::defaultHeight, &MM8PartyHeader::eyeLevel, &MM8PartyHeader::defaultEyeLevel,
        &MM8PartyHeader::radius, &MM8PartyHeader::yawGranularity, &MM8PartyHeader::walkSpeed,
        &MM8PartyHeader::yawRotationSpeed, &MM8PartyHeader::jumpStrength,
    };
    for (auto member : members)
        for (int64_t invalid : {int64_t(INT32_MIN) - 1, int64_t(INT32_MAX) + 1}) {
            auto header = readMM8PartyHeader(*record);
            header.*member = invalid;
            EXPECT_THROW(replaceMM8PartyHeader(header, record.get()), Exception);
            EXPECT_EQ(bytesOf(*record), original);
        }
    for (auto member : {&MM8PartyHeader::opaqueFirst, &MM8PartyHeader::opaqueLast}) {
        auto header = readMM8PartyHeader(*record);
        header.*member = uint64_t(UINT32_MAX) + 1;
        EXPECT_THROW(replaceMM8PartyHeader(header, record.get()), Exception);
        EXPECT_EQ(bytesOf(*record), original);
    }
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM7);
    party->height = 191;
    EXPECT_THROW(applyMM8PartyHeader(*record, party.get()), Exception);
    EXPECT_EQ(party->height, 191);
    EXPECT_THROW(captureMM8PartyHeader(*party, *record, record.get()), Exception);
    EXPECT_EQ(bytesOf(*record), original);
}

UNIT_TEST(MM8HazardRules, WaterAndLavaUseTheirNativeIntervalsAndSignedLowWordRollover) {
    const Time now = Time::fromTicks(1000);
    EXPECT_EQ(mm8::nextHazardDamageDeadline(now, false).ticks(), 1064);
    EXPECT_EQ(mm8::nextHazardDamageDeadline(now, true).ticks(), 1128);
    EXPECT_EQ(mm8::nextHazardDamageDeadline(Time::fromTicks(INT32_MAX), false).ticks(), int64_t(INT32_MIN) + 63);
    EXPECT_EQ(mm8::nextHazardDamageDeadline(Time::fromTicks(UINT32_MAX), true).ticks(), 127);
    EXPECT_EQ(mm8::nextHazardDamageDeadline(Time::fromTicks(int64_t(UINT32_MAX) + 1000), false).ticks(), 1063);
}

UNIT_TEST(MM8HazardRules, DamageKeepsItsCadencePastTheLowWord) {
    // Past 2^31 ticks of playing time the stored deadline read as long gone, and water and lava hurt every frame.
    for (bool lava : {false, true}) {
        for (int64_t start : {int64_t(1000), int64_t(INT32_MAX) - 100, int64_t(INT32_MAX) + 1000, int64_t(UINT32_MAX) - 100, int64_t(UINT32_MAX) + 1000}) {
            SCOPED_TRACE(fmt::format("lava={} start={}", lava, start));
            Time deadline = Time::fromTicks(start - 1);
            std::vector<int64_t> hits;
            for (int64_t tick = start; tick < start + 300; ++tick) {
                if (!mm8::hazardDamageDue(deadline, Time::fromTicks(tick)))
                    continue;
                hits.push_back(tick - start);
                deadline = mm8::nextHazardDamageDeadline(Time::fromTicks(tick), lava);
            }
            EXPECT_EQ(hits, lava ? std::vector<int64_t>({0, 129, 258}) : std::vector<int64_t>({0, 65, 130, 195, 260}));
        }
    }
}
