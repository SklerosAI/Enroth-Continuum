#include <array>
#include <cstdint>
#include <limits>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8DateRuntime.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static int64_t atSecond(int64_t seconds) { return (seconds * 128 + 29) / 30; }

static std::string scheduleBytes(const MM8DateSchedule &schedule) {
    Blob bytes;
    serialize(schedule, &bytes);
    return std::string(bytes.str());
}

static MM8DateSchedule patternedSchedule() {
    std::string bytes(324, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + i / 5 + 19) & 255);
    MM8DateSchedule result;
    deserialize(Blob::view(bytes), &result);
    result.count = 0;
    return result;
}

static MM8DateRuntime singleTimer(std::array<uint8_t, 4> date, uint32_t year, uint8_t after, int64_t last = 0) {
    auto schedule = makeFreshMM8DateSchedule();
    schedule.count = 1;
    schedule.records[0] = {last, 0x3D12, year, 1234, 7, date, 1, after, {0xA5, 0x5A}};
    return MM8DateRuntime(GameTitle::MM8, schedule);
}

UNIT_TEST(MM8DateRuntime, CopiedRawBankAndFreshConstructorKeepOpaqueDormantBytes) {
    auto raw = patternedSchedule();
    const auto expected = scheduleBytes(raw);
    const MM8DateRuntime runtime(GameTitle::MM8, raw);
    raw.records[9].eventId = 0;
    EXPECT_EQ(scheduleBytes(runtime.schedule()), expected);
    const auto fresh = MM8DateRuntime::fresh(GameTitle::MM8);
    EXPECT_EQ(fresh.count(), 0);
    for (const auto &row : fresh.schedule().records) {
        EXPECT_EQ(row.id, UINT32_MAX);
        EXPECT_EQ(row.yearPlusOne, UINT32_MAX);
        EXPECT_EQ(row.lastFiringTicks, 0);
        EXPECT_EQ(row.enabled, 0);
    }
    EXPECT_THROW(MM8DateRuntime::fresh(GameTitle::MM7), Exception);
    raw.count = -1;
    EXPECT_THROW(MM8DateRuntime(GameTitle::MM8, raw), Exception);
    raw.count = 10;
    EXPECT_THROW(MM8DateRuntime(GameTitle::MM8, raw), Exception);
}

UNIT_TEST(MM8DateRuntime, RegistrationAppendsDuplicateAndCopiesOnlyFirstOldTimestamp) {
    auto raw = patternedSchedule();
    raw.count = 1;
    raw.records[0] = {atSecond(61), 0x3D11, 1173, 10, 4, {2, 3, 4, 5}, 7, 2, {9, 8}};
    raw.records[1].padding = {0xA5, 0x5A};
    MM8DateRuntime runtime(GameTitle::MM8, raw);
    MM8DateRegistration registration{0x11, {24, 255, 0, 12}, 65535, 65535, 255, true};
    ASSERT_TRUE(runtime.registerTrigger(registration));
    auto expected = raw;
    expected.count = 2;
    expected.records[1] = {atSecond(61), 0x3D11, 65535, 65535, 255, {24, 255, 0, 12}, 0, 1, {0xA5, 0x5A}};
    EXPECT_EQ(runtime.schedule(), expected);
    runtime.enable(0x3D11, false);
    EXPECT_EQ(runtime.schedule().records[0].enabled, 0);
    EXPECT_EQ(runtime.schedule().records[1].enabled, 0);
    runtime.enable(0x3D11, true);
    EXPECT_EQ(runtime.schedule().records[0].enabled, 1);
    EXPECT_EQ(runtime.schedule().records[1].enabled, 0); // Enable never touches duplicate later rows.
    ASSERT_TRUE(runtime.registerTrigger(registration));
    EXPECT_EQ(runtime.schedule().records[2].lastFiringTicks, atSecond(61));
    EXPECT_EQ(raw.count, 1);
}

UNIT_TEST(MM8DateRuntime, NativeNineEntryCapAndInvalidRegistrationOrEnableAreAtomic) {
    auto runtime = MM8DateRuntime::fresh(GameTitle::MM8);
    for (uint32_t id = 0; id < 9; ++id)
        ASSERT_TRUE(runtime.registerTrigger({id, {1, 0, 0, 0}, 0, 100 + id, id, false}));
    const auto full = runtime.schedule();
    EXPECT_FALSE(runtime.registerTrigger({9}));
    EXPECT_EQ(runtime.schedule(), full);
    for (int kind = 0; kind < 5; ++kind) {
        MM8DateRegistration invalid;
        if (kind == 0)
            invalid.idByte = 256;
        else if (kind == 1)
            invalid.fullYearPlusOne = 65536;
        else if (kind == 2)
            invalid.dateOperands[3] = 256;
        else if (kind == 3)
            invalid.eventId = 65536;
        else
            invalid.triggerStep = 256;
        EXPECT_THROW(runtime.registerTrigger(invalid), Exception);
        EXPECT_EQ(runtime.schedule(), full);
    }
    EXPECT_THROW(runtime.enable(0x3DFF, true), Exception);
    EXPECT_EQ(runtime.schedule(), full);
    EXPECT_THROW(runtime.takeDue(9, 0), Exception);
    EXPECT_EQ(runtime.schedule(), full);
}

UNIT_TEST(MM8DateRuntime, HourMinuteAndOldMinuteGuardsRetainNativeNonRecurringBehavior) {
    auto freshLast = singleTimer({2, 0, 0, 0}, 0, 0);
    EXPECT_FALSE(freshLast.takeDue(0, atSecond(3600))); // Native last0 already has minute+1==1.
    auto runtime = singleTimer({2, 0, 0, 0}, 0, 0, atSecond(61));
    EXPECT_FALSE(runtime.takeDue(0, atSecond(3599)));
    ASSERT_EQ(runtime.takeDue(0, atSecond(3600)), (MM8DateFiring{1234, 7}));
    EXPECT_EQ(runtime.schedule().records[0].lastFiringTicks, atSecond(3600));
    EXPECT_FALSE(runtime.takeDue(0, atSecond(3601)));
    EXPECT_FALSE(runtime.takeDue(0, atSecond(25 * 3600))); // No guessed daily recurrence reset.
    auto after = singleTimer({2, 0, 0, 0}, 0, 1);
    EXPECT_FALSE(after.takeDue(0, atSecond(3600)));
    EXPECT_TRUE(after.takeDue(0, atSecond(3660)));
    EXPECT_TRUE(after.takeDue(0, atSecond(3660))); // EnableAfter is not a consumed one-shot alarm.
    EXPECT_EQ(after.schedule().records[0].lastFiringTicks, 0);
    auto rawEnabled = after.schedule();
    rawEnabled.records[0].enabled = 2; // Native enabled check is truthy, without normalization.
    rawEnabled.records[0].eventId = UINT32_MAX;
    rawEnabled.records[0].triggerStep = UINT32_MAX;
    MM8DateRuntime imported(GameTitle::MM8, rawEnabled);
    EXPECT_EQ(imported.takeDue(0, atSecond(3660)), (MM8DateFiring{UINT32_MAX, UINT32_MAX}));
    EXPECT_EQ(imported.schedule(), rawEnabled); // Outer event binding remains a separate checked owner.
    auto noncanonicalAfter = singleTimer({2, 0, 0, 0}, 0, 2);
    EXPECT_FALSE(noncanonicalAfter.takeDue(0, atSecond(3660))); // Native outer caller requires returnbyte==1.
    auto disabled = after.schedule();
    disabled.records[0].enabled = 0;
    MM8DateRuntime paused(GameTitle::MM8, disabled);
    EXPECT_FALSE(paused.takeDue(0, INT64_MIN)); // Disabled raw state has no calendar consumer.
}

UNIT_TEST(MM8DateRuntime, CalendarUsesDay28Week4Month12AndHierarchicalLowerOperands) {
    constexpr int64_t day = 86400;
    auto dayOnly = singleTimer({2, 3, 0, 0}, 0, 0, atSecond(61));
    EXPECT_FALSE(dayOnly.takeDue(0, atSecond(day + 3600)));
    EXPECT_TRUE(dayOnly.takeDue(0, atSecond(2 * day + 3600)));
    // A specified week enters native49DBCD's minute+1-versus0 path, even at an exact matching minute.
    auto exactWeek = singleTimer({1, 8, 2, 0}, 0, 0, atSecond(61));
    EXPECT_FALSE(exactWeek.takeDue(0, atSecond(7 * day)));
    auto weekAfter = singleTimer({1, 8, 2, 0}, 0, 1, atSecond(61));
    EXPECT_TRUE(weekAfter.takeDue(0, atSecond(7 * day)));
    EXPECT_EQ(weekAfter.schedule().records[0].lastFiringTicks, atSecond(61));
    auto monthAfter = singleTimer({1, 1, 1, 2}, 0, 1);
    EXPECT_FALSE(monthAfter.takeDue(0, atSecond(27 * day)));
    EXPECT_TRUE(monthAfter.takeDue(0, atSecond(28 * day))); // Byte+27 is month, not year.
    auto zeroLower = singleTimer({0, 0, 0, 1}, 0, 1);
    EXPECT_TRUE(zeroLower.takeDue(0, 0)); // Matched month forces compare week1 > operand0.
    auto allWildcards = singleTimer({0, 0, 0, 0}, 0, 1);
    EXPECT_FALSE(allWildcards.takeDue(0, atSecond(100 * day)));
    auto fullYear = singleTimer({1, 1, 1, 1}, 1174, 1);
    EXPECT_FALSE(fullYear.takeDue(0, 0));
    EXPECT_TRUE(fullYear.takeDue(0, atSecond(336 * day))); // Year1173 has FullYearPlusOne1174.
    EXPECT_TRUE(fullYear.takeDue(0, atSecond(672 * day))); // Later full year returns EnableAfter immediately.
    auto yearNoMonth = singleTimer({0, 0, 0, 0}, 1173, 1);
    EXPECT_TRUE(yearNoMonth.takeDue(0, 0)); // Full year equality forces month1 > operand0.
}

UNIT_TEST(MM8DateRuntime, ValueDispatchAndPerRowPollingPermitNativeCallbackChronology) {
    auto runtime = MM8DateRuntime::fresh(GameTitle::MM8);
    ASSERT_TRUE(runtime.registerTrigger({1, {1, 0, 0, 0}, 0, 100, 7, true}));
    ASSERT_TRUE(runtime.registerTrigger({2, {1, 0, 0, 0}, 0, 200, 8, true}));
    runtime.enable(0x3D01, true);
    const auto first = runtime.takeDue(0, atSecond(60));
    ASSERT_EQ(first, (MM8DateFiring{100, 7}));
    // Model the first callback enabling a later row and appending an enabled third row.
    runtime.enable(0x3D02, true);
    ASSERT_TRUE(runtime.registerTrigger({3, {1, 0, 0, 0}, 0, 300, 9, true}));
    runtime.enable(0x3D03, true);
    EXPECT_EQ(runtime.takeDue(1, atSecond(60)), (MM8DateFiring{200, 8}));
    EXPECT_EQ(runtime.takeDue(2, atSecond(60)), (MM8DateFiring{300, 9}));
    EXPECT_EQ(first, (MM8DateFiring{100, 7})); // No borrowed reference changed beneath a dispatched callback.
    EXPECT_EQ(runtime.count(), 3);
}

UNIT_TEST(MM8DateRuntime, CalendarWidthFailuresPreserveBankAndDormantUnsupportedTimestamps) {
    constexpr int64_t maximumTicks = ((int64_t{INT32_MAX} + 1) * 128 - 1) / 30;
    auto runtime = singleTimer({1, 1, 1, 1}, UINT32_MAX, 1, maximumTicks);
    const auto before = runtime.schedule();
    EXPECT_FALSE(runtime.takeDue(0, maximumTicks));
    EXPECT_THROW(runtime.takeDue(0, maximumTicks + 1), Exception);
    EXPECT_THROW(runtime.takeDue(0, -1), Exception);
    EXPECT_EQ(runtime.schedule(), before);
    for (int64_t invalid : {INT64_MIN, int64_t{-1}, maximumTicks + 1, INT64_MAX}) {
        auto raw = before;
        raw.records[0].lastFiringTicks = invalid;
        EXPECT_THROW(MM8DateRuntime(GameTitle::MM8, raw), Exception);
        raw.records[0].enabled = 0;
        MM8DateRuntime dormant(GameTitle::MM8, raw);
        EXPECT_THROW(dormant.enable(0x3D12, true), Exception);
        EXPECT_EQ(dormant.schedule(), raw);
        EXPECT_NO_THROW(dormant.enable(0x3D12, false));
        EXPECT_EQ(dormant.schedule(), raw);
    }
}
