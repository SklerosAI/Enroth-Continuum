#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8DateSchedule.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string scheduleBytes(const MM8DateSchedule &src) {
    Blob bytes;
    serialize(src, &bytes);
    return std::string(bytes.str());
}

UNIT_TEST(MM8DateSchedule, AllRawRecordsFlagsPaddingAndSignedCountAreLossless) {
    std::string raw(324, '\0');
    for (size_t i = 0; i < raw.size(); i++)
        raw[i] = static_cast<char>(i * 73 + 217);
    MM8DateSchedule schedule;
    deserialize(Blob::fromString(raw), &schedule);
    EXPECT_EQ(scheduleBytes(schedule), raw);
    auto last = schedule.records.back();
    last.lastFiringTicks = std::numeric_limits<int64_t>::min();
    last.id = 0xFFFFFFFF;
    last.yearPlusOne = 0x80000000;
    last.padding = {0xFE, 0xFF};
    schedule.records.back() = last;
    auto expected = raw;
    expected.replace(288, 8, std::string("\0\0\0\0\0\0\0\x80", 8));
    expected.replace(296, 4, std::string(4, static_cast<char>(0xFF)));
    expected.replace(300, 4, std::string("\0\0\0\x80", 4));
    expected[318] = static_cast<char>(0xFE);
    expected[319] = static_cast<char>(0xFF);
    EXPECT_EQ(scheduleBytes(schedule), expected);
    for (int32_t count : {std::numeric_limits<int32_t>::min(), int32_t(-1), int32_t(0), std::numeric_limits<int32_t>::max()}) {
        schedule.count = count;
        MM8DateSchedule roundtrip;
        deserialize(Blob::fromString(scheduleBytes(schedule)), &roundtrip);
        EXPECT_EQ(roundtrip, schedule);
    }
}

UNIT_TEST(MM8DateSchedule, FreshEmptyDefaultsAreNotAnAllZeroBank) {
    const auto fresh = makeFreshMM8DateSchedule();
    std::string expected(324, '\0');
    for (size_t i = 0; i < 10; i++)
        expected.replace(i * 32 + 8, 8, std::string(8, static_cast<char>(0xFF)));
    EXPECT_EQ(scheduleBytes(fresh), expected);
    EXPECT_NE(scheduleBytes(fresh), std::string(324, '\0'));
    EXPECT_EQ(fresh.count, 0);
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(fresh));
}

UNIT_TEST(MM8DateSchedule, RuntimeValidationOnlyConsumesEnabledRowsAndNeverChangesBytes) {
    MM8DateSchedule schedule;
    deserialize(Blob::fromString(std::string(324, static_cast<char>(0xFD))), &schedule);
    schedule.count = 9;
    for (size_t i = 0; i < 9; ++i)
        schedule.records[i].enabled = 0;
    const auto dormant = schedule;
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(schedule));
    EXPECT_EQ(schedule, dormant);
    auto &active = schedule.records[8];
    active.enabled = 7; // Native truth is nonzero, rather than a normalized bool.
    active.lastFiringTicks = 0;
    active.eventId = UINT16_MAX;
    active.triggerStep = UINT8_MAX;
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(schedule));
    const auto supported = schedule;
    constexpr int64_t maximumTicks = ((int64_t{INT32_MAX} + 1) * 128 - 1) / 30;
    active.lastFiringTicks = maximumTicks;
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(schedule));
    for (int64_t ticks : {-int64_t{1}, maximumTicks + 1}) {
        active.lastFiringTicks = ticks;
        const auto before = schedule;
        EXPECT_THROW(validateMM8DateScheduleForRuntime(schedule), Exception);
        EXPECT_EQ(schedule, before);
    }
    schedule = supported;
    schedule.records[8].eventId = UINT16_MAX + uint32_t{1};
    EXPECT_THROW(validateMM8DateScheduleForRuntime(schedule), Exception);
    schedule = supported;
    schedule.records[8].triggerStep = UINT8_MAX + uint32_t{1};
    EXPECT_THROW(validateMM8DateScheduleForRuntime(schedule), Exception);
    for (int32_t count : {-1, 10, std::numeric_limits<int32_t>::max()}) {
        schedule = dormant;
        schedule.count = count;
        const auto before = schedule;
        EXPECT_THROW(validateMM8DateScheduleForRuntime(schedule), Exception);
        EXPECT_EQ(schedule, before);
    }
}

UNIT_TEST(MM8DateSchedule, ActiveBankPreflightsCurrentCalendarBeforePublication) {
    auto schedule = makeFreshMM8DateSchedule();
    schedule.count = 1;
    schedule.records[0].eventId = 5;
    schedule.records[0].enabled = 1;
    const auto original = schedule;
    constexpr int64_t maximumTicks = ((int64_t{INT32_MAX} + 1) * 128 - 1) / 30;
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(schedule, maximumTicks));
    for (int64_t ticks : {-int64_t{1}, maximumTicks + 1}) {
        EXPECT_THROW(validateMM8DateScheduleForRuntime(schedule, ticks), Exception);
        EXPECT_EQ(schedule, original);
    }
    schedule.records[0].enabled = 0;
    EXPECT_NO_THROW(validateMM8DateScheduleForRuntime(schedule, std::numeric_limits<int64_t>::max()));
}

UNIT_TEST(MM8DateSchedule, WrongRawSizeLeavesPriorBankUnchanged) {
    auto schedule = makeFreshMM8DateSchedule();
    const auto before = schedule;
    for (size_t size : {0, 323, 325}) {
        EXPECT_THROW(deserialize(Blob::fromString(std::string(size, 'x')), &schedule), Exception);
        EXPECT_EQ(schedule, before);
    }
}
