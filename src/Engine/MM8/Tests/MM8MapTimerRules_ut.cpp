#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8MapTimerRules.h"

static constexpr int64_t epoch = int64_t{1} << 32;

static mm8::MapTimerTail patternedTail() {
    mm8::MapTimerTail result;
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<uint8_t>(i * 17 + 3);
    return result;
}

UNIT_TEST(MM8MapTimerRules, NativeTailWordsUseYearMonthWeekDayAndKeepAllOtherBytes) {
    const auto original = patternedTail();
    constexpr std::array<size_t, 4> offsets = {8, 12, 16, 20};
    constexpr std::array<uint8_t, 4> nativeWord = {0x98, 0xBA, 0xDC, 0xFE};
    for (size_t index = 0; index < 4; ++index) {
        const auto kind = static_cast<mm8::MapTimerKind>(index);
        const auto actual = mm8::withMapTimerWord(original, kind, 0xFEDCBA98);
        auto expected = original;
        std::ranges::copy(nativeWord, expected.begin() + offsets[index]);
        EXPECT_EQ(actual, expected);
        EXPECT_EQ(mm8::mapTimerWord(expected, kind), 0xFEDCBA98u);
    }
    EXPECT_THROW(mm8::mapTimerWord(original, static_cast<mm8::MapTimerKind>(-1)), std::invalid_argument);
    EXPECT_THROW(mm8::withMapTimerWord(original, static_cast<mm8::MapTimerKind>(4), 0), std::invalid_argument);
}

UNIT_TEST(MM8MapTimerRules, KindSelectionRetainsNativePrecedenceAndPeriods) {
    mm8::MapTimerSpec spec;
    EXPECT_EQ(mm8::mapTimerKind(spec), mm8::MapTimerKind::Day);
    spec.eachWeek = 255;
    EXPECT_EQ(mm8::mapTimerKind(spec), mm8::MapTimerKind::Week);
    spec.eachMonth = 2;
    EXPECT_EQ(mm8::mapTimerKind(spec), mm8::MapTimerKind::Month);
    spec.eachYear = 1;
    EXPECT_EQ(mm8::mapTimerKind(spec), mm8::MapTimerKind::Year);
    EXPECT_EQ(mm8::mapTimerPeriod(mm8::MapTimerKind::Year), 123863040);
    EXPECT_EQ(mm8::mapTimerPeriod(mm8::MapTimerKind::Month), 10321920);
    EXPECT_EQ(mm8::mapTimerPeriod(mm8::MapTimerKind::Week), 2580480);
    EXPECT_EQ(mm8::mapTimerPeriod(mm8::MapTimerKind::Day), 368640);
}

UNIT_TEST(MM8MapTimerRules, ExpansionKeepsStrictEpochEqualityAndTheEarlyZeroShortcut) {
    auto tail = mm8::withMapTimerWord({}, mm8::MapTimerKind::Day, 100);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 1, epoch + 100, false), 100);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 1, epoch + 101, false), epoch + 100);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, epoch + 100, 4 * epoch + 101, true), 100);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, epoch + 101, 0, true), epoch + 100);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 1, 4 * epoch + 101, false), 4 * epoch + 100);
    tail = {};
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 0, 4 * epoch + 1, false), 0);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 0, -1, false), 0); // Clock is not consumed.
    tail = mm8::withMapTimerWord(tail, mm8::MapTimerKind::Day, UINT32_MAX);
    EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Day, 1, 2 * epoch - 1, false), epoch - 1);
}

UNIT_TEST(MM8MapTimerRules, ExpansionAgreesWithIndependentLiteralOracleAcrossEpochBoundaries) {
    // Literal transcription of the official helper's loop, deliberately distinct from the constant-time producer.
    for (uint32_t word : {0u, 1u, 100u, 0x7FFFFFFFu, 0x80000000u, UINT32_MAX}) {
        for (int64_t reference : {int64_t{1}, epoch - 1, epoch, epoch + 1, 2 * epoch, 4 * epoch + 101}) {
            int64_t expected = word;
            while (expected + epoch < reference)
                expected += epoch;
            const auto tail = mm8::withMapTimerWord({}, mm8::MapTimerKind::Year, word);
            EXPECT_EQ(mm8::expandedMapTimerWord(tail, mm8::MapTimerKind::Year, 1, reference, false), expected);
        }
    }
}

UNIT_TEST(MM8MapTimerRules, ValidationRetainsExactAgeAndResetsStrictlyOlderOrUnsignedFutureWords) {
    const auto original = patternedTail();
    auto tail = original;
    constexpr int64_t visit = 200000000;
    const std::array<uint32_t, 4> exact = {76136960, 189678080, 197419520, 199631360};
    for (size_t index = 0; index < exact.size(); ++index)
        tail = mm8::withMapTimerWord(tail, static_cast<mm8::MapTimerKind>(index), exact[index]);
    EXPECT_EQ(mm8::validatedMapTimerTail(tail, visit), tail);
    for (size_t index = 0; index < exact.size(); ++index) {
        const auto kind = static_cast<mm8::MapTimerKind>(index);
        auto tooOld = mm8::withMapTimerWord(tail, kind, exact[index] - 1);
        const auto validated = mm8::validatedMapTimerTail(tooOld, visit);
        EXPECT_EQ(validated, mm8::withMapTimerWord(tail, kind, visit));
        const auto future = mm8::withMapTimerWord(tail, kind, visit + 1);
        EXPECT_EQ(mm8::validatedMapTimerTail(future, visit), mm8::withMapTimerWord(tail, kind, visit));
    }
    EXPECT_EQ(mm8::validatedMapTimerTail(tail, visit), tail); // Value API never changes the input.
}

UNIT_TEST(MM8MapTimerRules, FirstVisitValidationKeepsOpaquePrefixAndClearsExactlyFourWords) {
    const auto original = patternedTail();
    const auto actual = mm8::validatedMapTimerTail(original, 0);
    for (size_t i = 0; i < actual.size(); ++i)
        EXPECT_EQ(actual[i], i < 8 ? original[i] : 0);
    auto wrapped = mm8::withMapTimerWord(actual, mm8::MapTimerKind::Day, 5);
    wrapped = mm8::withMapTimerWord(wrapped, mm8::MapTimerKind::Year, 5);
    wrapped = mm8::withMapTimerWord(wrapped, mm8::MapTimerKind::Month, 5);
    wrapped = mm8::withMapTimerWord(wrapped, mm8::MapTimerKind::Week, 5);
    EXPECT_EQ(mm8::validatedMapTimerTail(wrapped, epoch + 10), wrapped);
}

UNIT_TEST(MM8MapTimerRules, DailyAlarmsUseTodayThenStrictFutureAndAllowHoursPastTwentyThree) {
    mm8::MapTimerSpec spec;
    spec.hour = 10;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 138240), 153600); // 09:00 -> 10:00 today.
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 153600), 522240); // Exactly10:00 -> tomorrow.
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 153601), 522240);
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 1000, 153600), 522240);
    spec.hour = 48;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 15360), 737280);
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 737280, 737280), 1474560);
    spec.hour = 0;
    spec.second = 1;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0), 4); // Exact floor(256/60), not rounded seconds.
}

UNIT_TEST(MM8MapTimerRules, LongTimerFirstVisitIsImmediateButRetainedVisitUsesExpandedKindOwner) {
    mm8::MapTimerSpec spec;
    spec.onLongTimer = true;
    auto tail = mm8::withMapTimerWord({}, mm8::MapTimerKind::Day, 360000);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, tail, 0, 138240), 0);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, tail, 400000, 400100), 728640);
    tail = mm8::withMapTimerWord(tail, mm8::MapTimerKind::Day, 40);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, tail, epoch + 50, epoch + 100), epoch + 368680);
    spec.onLongTimer = false;
    spec.eachYear = 1;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 100), 123863140);
}

UNIT_TEST(MM8MapTimerRules, RetriggerKeepsNativeEqualityButStrictlyOverdueClampsBeforeOneDispatch) {
    mm8::MapTimerSpec spec;
    spec.onLongTimer = true;
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 1000, 369640), 369640); // next==now remains due.
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 1000, 369641), 738281); // next<now -> now+period.
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 1000, 1001), 369640);
    spec.onLongTimer = false;
    spec.eachWeek = 1;
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 1000, 5161961), 7742441);
}

UNIT_TEST(MM8MapTimerRules, FiringPublicationKeepsOtherKindsAndOpaqueBytesAndUsesTheLowWord) {
    mm8::MapTimerSpec spec;
    spec.onLongTimer = true;
    spec.eachMonth = 1;
    const auto original = patternedTail();
    EXPECT_EQ(mm8::withMapTimerFiring(original, spec, epoch + 123),
              mm8::withMapTimerWord(original, mm8::MapTimerKind::Month, 123));
    spec.onLongTimer = false;
    EXPECT_THROW(mm8::withMapTimerFiring(original, spec, 1), std::invalid_argument);
}

UNIT_TEST(MM8MapTimerRules, AlternateCountdownsAndInvalidConsumedClocksRefuseWithoutMutation) {
    mm8::MapTimerSpec spec;
    spec.alternateHalfMinutes = 5;
    const auto original = patternedTail();
    EXPECT_THROW(mm8::fixedMapTimerFirstAlarm(spec, original, 1, 1), std::invalid_argument);
    EXPECT_THROW(mm8::fixedMapTimerNextAlarm(spec, 0, 1), std::invalid_argument);
    EXPECT_THROW(mm8::withMapTimerFiring(original, spec, 1), std::invalid_argument);
    EXPECT_EQ(original, patternedTail());
    EXPECT_THROW(mm8::validatedMapTimerTail(original, -1), std::invalid_argument);
    EXPECT_THROW(mm8::expandedMapTimerWord(original, mm8::MapTimerKind::Day, 1, -1, false), std::invalid_argument);
    spec.alternateHalfMinutes = 0;
    EXPECT_THROW(mm8::fixedMapTimerNextAlarm(spec, 2, 1), std::invalid_argument);
    EXPECT_THROW(mm8::fixedMapTimerFirstAlarm(spec, original, 1, -1), std::invalid_argument);
}

UNIT_TEST(MM8MapTimerRules, PassedClockBorrowMatchesIndependentCompiledDllVectorsWithoutRefusal) {
    mm8::MapTimerSpec spec;
    spec.hour = 10;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0x7FFFFFFF), 2147850240);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0x80000000), -2147239936LL);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0xFFFFFFFF), 88064);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0x100000000LL), 4295178240LL);
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(spec, {}, 1, 0x180000000LL), 2147850240);
    EXPECT_EQ(mm8::fixedMapTimerNextAlarm(spec, 0, 0x80000000), -2147239936LL);
}

UNIT_TEST(MM8MapTimerRules, OrdinaryYearMonthWeekDoNotUseTheDailySignedLowWordBorrow) {
    // Native unhooked4410C9..4411FA: exact float-conversion vectors. The existing integer-period approximation
    // remains within256 ticks here; full original float rounding stays explicitly deferred beyond this regression.
    constexpr std::array<int64_t, 2> clocks = {0x80000000LL, 0xFFFFFFFFLL};
    constexpr std::array<std::array<int64_t, 3>, 2> native = {{
        {2271346806LL, 2157805680LL, 2150064240LL},
        {4418830562LL, 4305289436LL, 4297547995LL},
    }};
    for (size_t row = 0; row < clocks.size(); ++row) {
        for (int kind = 0; kind < 3; ++kind) {
            mm8::MapTimerSpec spec;
            spec.eachYear = kind == 0;
            spec.eachMonth = kind == 1;
            spec.eachWeek = kind == 2;
            const int64_t alarm = mm8::fixedMapTimerFirstAlarm(spec, {}, 1, clocks[row]);
            EXPECT_GT(alarm, clocks[row]); // The prior borrowed path scheduled negative/past unsigned alarms.
            EXPECT_GE(alarm, native[row][kind] - 256);
            EXPECT_LE(alarm, native[row][kind] + 256);
        }
    }
}

// Native ordinary-week setup first converts ticks to whole seconds, then rebuilds the calendar and converts
// back. These literal vectors agree under all legal x87 precision/rounding modes; no mode is selected here.
// At clock2: trunc(2*15/64)=0 seconds; rebuilding one week gives604800 seconds; the byte-derived return scale
// produces an integral alarm2580480 after truncation. Adding period directly to raw clock2 is two ticks late.
UNIT_TEST(MM8MapTimerRules, OrdinaryWeeklySetupRetainsTheNativeWholeSecondCalendarBoundary) {
    mm8::MapTimerSpec weekly;
    weekly.eachWeek = 1;
    EXPECT_FALSE(weekly.onLongTimer); // Ordinary OnTimer is the struct's default command kind.
    const auto tail = patternedTail();
    constexpr std::array<int64_t, 3> clocks = {2, 5, 64};
    constexpr std::array<int64_t, 3> nativeAlarms = {2580480, 2580484, 2580544};
    for (size_t index = 0; index < clocks.size(); ++index)
        EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(weekly, tail, 1, clocks[index]), nativeAlarms[index]);
    EXPECT_EQ(tail, patternedTail());
}

UNIT_TEST(MM8MapTimerRules, WeeklyPrecisionControlKeepsDailyLongAndInvalidClockPoliciesSeparate) {
    mm8::MapTimerSpec daily; // Default ordinary daily setup uses the GF integer helper, not the original calendar.
    const auto tail = mm8::withMapTimerWord(patternedTail(), mm8::MapTimerKind::Week, 1);
    const auto original = tail;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(daily, tail, 1, 2), 368640);
    mm8::MapTimerSpec weekly;
    weekly.eachWeek = 1;
    weekly.onLongTimer = true;
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(weekly, tail, 1, 2), 2580481); // Retained marker1 + exact GF period.
    EXPECT_EQ(mm8::fixedMapTimerFirstAlarm(weekly, tail, 0, 2), 0); // Native first-visit immediate long timer.
    weekly.onLongTimer = false;
    EXPECT_THROW(mm8::fixedMapTimerFirstAlarm(weekly, tail, 1, -1), std::invalid_argument);
    EXPECT_THROW(mm8::fixedMapTimerFirstAlarm(weekly, tail, -1, 2), std::invalid_argument);
    EXPECT_EQ(tail, original);
}
