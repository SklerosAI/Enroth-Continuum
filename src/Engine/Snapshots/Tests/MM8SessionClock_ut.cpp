#include <array>
#include <cstdint>
#include <limits>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8SessionClock.h"
#include "Engine/Timer.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string clockBytes(const MM8SessionClock &src) {
    Blob bytes;
    serialize(src, &bytes);
    return std::string(bytes.str());
}

UNIT_TEST(MM8SessionClock, AllTenWordsRemainLosslessAndTruncationCannotPublish) {
    std::string raw(40, '\0');
    for (size_t i = 0; i < raw.size(); i++)
        raw[i] = static_cast<char>(i * 97 + 31);
    MM8SessionClock clock;
    deserialize(Blob::fromString(raw), &clock);
    EXPECT_EQ(clockBytes(clock), raw);
    for (size_t size : {0, 39, 41}) {
        EXPECT_THROW(deserialize(Blob::fromString(std::string(size, 'x')), &clock), Exception);
        EXPECT_EQ(clockBytes(clock), raw);
    }
    clock.totalElapsedTicks = 0xFFFFFFFF;
    clock.unknown18 = 0x80000000;
    std::string expected = raw;
    expected.replace(36, 4, std::string(4, static_cast<char>(0xFF)));
    expected.replace(24, 4, std::string("\0\0\0\x80", 4));
    EXPECT_EQ(clockBytes(clock), expected);
}

UNIT_TEST(MM8SessionClock, FreshDefaultsHaveProvenReadyButDoNotInventElapsedSimulationTime) {
    const auto clock = makeFreshMM8SessionClock();
    std::string expected(40, '\0');
    expected[0] = 1;
    EXPECT_EQ(clockBytes(clock), expected);
    EXPECT_EQ(clock.totalElapsedTicks, 0);
}

UNIT_TEST(MM8SessionClock, ApplyRebasesDetachedTimerWithoutSamplingStalePlatformSnapshots) {
    auto clock = makeFreshMM8SessionClock();
    clock.paused = 0;
    clock.turnBased = 1;
    clock.platformTicks = 0xFFFFFFFF;
    clock.pauseTicks = 0xFFFFFFFE;
    clock.turnBasedTicks = 0xFFFFFFFD;
    clock.frameDelta = 0xFFFFFFFF;
    clock.fixedPointBits = 0x80000000;
    clock.totalElapsedTicks = 0xFFFFFFFF;
    const auto original = clock;
    Timer destination;
    destination.setTurnBased(true); // This transition does not sample a platform clock.
    applyMM8SessionClock(clock, &destination);
    EXPECT_TRUE(destination.isPaused());
    EXPECT_FALSE(destination.isTurnBased());
    EXPECT_EQ(destination.dt().ticks(), 0);
    EXPECT_EQ(destination.time().ticks(), 0xFFFFFFFFLL);
    EXPECT_EQ(clock, original);
    for (int flag = 0; flag < 3; flag++) {
        auto malformed = clock;
        if (flag == 0)
            malformed.ready = 2;
        else if (flag == 1)
            malformed.paused = 0xFFFFFFFF;
        else
            malformed.turnBased = 2;
        EXPECT_THROW(applyMM8SessionClock(malformed, &destination), Exception);
        EXPECT_EQ(destination.time().ticks(), 0xFFFFFFFFLL);
        EXPECT_TRUE(destination.isPaused());
        EXPECT_FALSE(destination.isTurnBased());
    }
}

UNIT_TEST(MM8SessionClock, PortRebaseCaptureChecksUnsignedTotalAndPreservesOnlyUnknownWord) {
    MM8SessionClock original;
    deserialize(Blob::fromString(std::string(40, static_cast<char>(0xB6))), &original);
    const std::string originalBytes = clockBytes(original);
    for (int64_t ticks : {int64_t(0), int64_t(0xFFFFFFFF)}) {
        Timer source;
        source.restorePausedSimulationTime(Duration::fromTicks(ticks));
        auto captured = captureMM8SessionClockPortRebased(source, original);
        auto expected = makeFreshMM8SessionClock();
        expected.paused = 1;
        expected.unknown18 = original.unknown18;
        expected.totalElapsedTicks = ticks;
        EXPECT_EQ(captured, expected);
        EXPECT_EQ(source.time().ticks(), ticks);
        EXPECT_EQ(source.dt().ticks(), 0);
        EXPECT_TRUE(source.isPaused());
        EXPECT_FALSE(source.isTurnBased());
    }
    Timer running;
    running.setTurnBased(true);
    auto captured = captureMM8SessionClockPortRebased(running, original);
    EXPECT_EQ(captured.turnBased, 0);
    EXPECT_EQ(captured.paused, 1);
    EXPECT_FALSE(running.isPaused());
    EXPECT_TRUE(running.isTurnBased());
    for (int64_t ticks : {int64_t(-1), int64_t(0x100000000), std::numeric_limits<int64_t>::max()}) {
        running.restorePausedSimulationTime(Duration::fromTicks(ticks));
        EXPECT_THROW(captureMM8SessionClockPortRebased(running, original), Exception);
        EXPECT_EQ(running.time().ticks(), ticks);
    }
    EXPECT_EQ(clockBytes(original), originalBytes);
}
