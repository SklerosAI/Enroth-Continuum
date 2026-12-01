#include "MM8SessionClock.h"

#include <array>
#include <limits>
#include <string>
#include <utility>

#include "Engine/Timer.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

void deserialize(const Blob &src, MM8SessionClock *dst) {
    if (src.size() != 40)
        throw Exception("Native MM8 session clock needs exactly40 bytes");
    std::array<uint32_t, 10> words = {};
    const auto *bytes = static_cast<const unsigned char *>(src.data());
    for (size_t i = 0; i < words.size(); i++)
        for (size_t j = 0; j < 4; j++)
            words[i] |= static_cast<uint32_t>(bytes[4 * i + j]) << (8 * j);
    *dst = {words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7], words[8], words[9]};
}

void serialize(const MM8SessionClock &src, Blob *dst) {
    const std::array<uint32_t, 10> words = {src.ready, src.paused, src.turnBased, src.platformTicks, src.pauseTicks,
        src.turnBasedTicks, src.unknown18, src.frameDelta, src.fixedPointBits, src.totalElapsedTicks};
    std::string bytes(40, '\0');
    for (size_t i = 0; i < words.size(); i++)
        for (size_t j = 0; j < 4; j++)
            bytes[4 * i + j] = static_cast<char>(words[i] >> (8 * j));
    *dst = Blob::fromString(std::move(bytes));
}

MM8SessionClock makeFreshMM8SessionClock() {
    MM8SessionClock result;
    result.ready = 1;
    return result;
}

void applyMM8SessionClock(const MM8SessionClock &src, Timer *dst) {
    if (src.ready > 1 || src.paused > 1 || src.turnBased > 1)
        throw Exception("MM8 session clock flags are outside the supported canonical subset");
    dst->restorePausedSimulationTime(Duration::fromTicks(src.totalElapsedTicks));
}

MM8SessionClock captureMM8SessionClockPortRebased(const Timer &src, const MM8SessionClock &original) {
    const int64_t ticks = src.time().ticks();
    if (ticks < 0 || static_cast<uint64_t>(ticks) > std::numeric_limits<uint32_t>::max())
        throw Exception("MM8 session simulation time does not fit unsigned32");
    MM8SessionClock result;
    result.ready = 1;
    result.paused = 1;
    result.unknown18 = original.unknown18;
    result.totalElapsedTicks = static_cast<uint32_t>(ticks);
    return result;
}
