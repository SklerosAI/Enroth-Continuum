#include "MM8MapTimerRules.h"

#include <bit>
#include <stdexcept>

namespace mm8 {

static constexpr uint64_t epochTicks = uint64_t{1} << 32;
static constexpr std::array<int64_t, 4> periods = {123863040, 10321920, 2580480, 368640};

static size_t kindIndex(MapTimerKind kind) {
    const int index = static_cast<int>(kind);
    if (index < 0 || index >= static_cast<int>(periods.size()))
        throw std::invalid_argument("MM8 map timer kind is outside its four native words");
    return static_cast<size_t>(index);
}

static void requireClock(int64_t ticks) {
    if (ticks < 0)
        throw std::invalid_argument("MM8 map timer consumes a negative clock");
}

static void requireCalendarTimer(const MapTimerSpec &spec) {
    if (spec.alternateHalfMinutes)
        throw std::invalid_argument("MM8 calendar rules cannot consume an alternate countdown");
}

static int64_t wrappedAdd(int64_t ticks, int64_t amount) {
    return std::bit_cast<int64_t>(static_cast<uint64_t>(ticks) + static_cast<uint64_t>(amount));
}

static uint64_t passedCalendarClock(int64_t ticks) {
    requireClock(ticks);
    // Official DLL033090D8..033090E2 sign-extends the passed low dword before adding high<<32.
    const uint64_t bits = static_cast<uint64_t>(ticks);
    return bits - ((bits & (uint64_t{1} << 31)) ? epochTicks : 0);
}

MapTimerKind mapTimerKind(const MapTimerSpec &spec) {
    if (spec.eachYear)
        return MapTimerKind::Year;
    if (spec.eachMonth)
        return MapTimerKind::Month;
    if (spec.eachWeek)
        return MapTimerKind::Week;
    return MapTimerKind::Day;
}

int64_t mapTimerPeriod(MapTimerKind kind) { return periods[kindIndex(kind)]; }

uint32_t mapTimerWord(const MapTimerTail &tail, MapTimerKind kind) {
    const size_t offset = 8 + kindIndex(kind) * 4;
    uint32_t word = 0;
    for (size_t byte = 0; byte < 4; ++byte)
        word |= uint32_t(tail[offset + byte]) << (byte * 8);
    return word;
}

MapTimerTail withMapTimerWord(const MapTimerTail &tail, MapTimerKind kind, uint32_t word) {
    const size_t offset = 8 + kindIndex(kind) * 4;
    MapTimerTail result = tail;
    for (size_t byte = 0; byte < 4; ++byte)
        result[offset + byte] = static_cast<uint8_t>(word >> (byte * 8));
    return result;
}

int64_t expandedMapTimerWord(const MapTimerTail &tail, MapTimerKind kind, int64_t lastVisitTicks,
                             int64_t nowTicks, bool first) {
    requireClock(lastVisitTicks);
    const uint64_t word = mapTimerWord(tail, kind);
    if (!lastVisitTicks && !word)
        return 0; // Native shortcut occurs before selecting or consuming the current clock.
    if (!first)
        requireClock(nowTicks);
    const uint64_t reference = static_cast<uint64_t>(first ? lastVisitTicks : nowTicks);
    uint64_t result = word;
    if (reference > word)
        result += ((reference - word - 1) / epochTicks) * epochTicks;
    return static_cast<int64_t>(result); // result<=max(reference-1, UINT32_MAX), within supported signed range.
}

MapTimerTail validatedMapTimerTail(const MapTimerTail &tail, int64_t lastVisitTicks) {
    requireClock(lastVisitTicks);
    MapTimerTail result = tail;
    for (size_t index = 0; index < periods.size(); ++index) {
        const auto kind = static_cast<MapTimerKind>(index);
        const uint64_t previous = expandedMapTimerWord(tail, kind, lastVisitTicks, 0, true);
        // Compiled official DLL03309212..0330922C confirms unsigned64 subtraction and compare.
        const uint64_t age = static_cast<uint64_t>(lastVisitTicks) - previous;
        if (!lastVisitTicks || age > static_cast<uint64_t>(periods[index]))
            result = withMapTimerWord(result, kind, static_cast<uint32_t>(lastVisitTicks));
    }
    return result;
}

static int64_t nextDailyAlarm(const MapTimerSpec &spec, int64_t nowTicks) {
    const uint64_t passedTime = passedCalendarClock(nowTicks);
    // Exact official integer formula. Hour values above23 remain meaningful authored inputs.
    const int64_t offset = (int64_t(spec.hour) * 60 + spec.minute) * 256 + int64_t(spec.second) * 256 / 60;
    const uint64_t period = mapTimerPeriod(MapTimerKind::Day);
    uint64_t alarm = passedTime - passedTime % period + static_cast<uint64_t>(offset);
    // Compiled official DLL03309165 uses unsigned remainder, but03309185..03309192 compares signed carriers.
    if (std::bit_cast<int64_t>(alarm) <= std::bit_cast<int64_t>(passedTime))
        alarm += period;
    return std::bit_cast<int64_t>(alarm);
}

int64_t fixedMapTimerFirstAlarm(const MapTimerSpec &spec, const MapTimerTail &validatedTail,
                               int64_t lastVisitTicks, int64_t nowTicks) {
    requireCalendarTimer(spec);
    requireClock(lastVisitTicks);
    requireClock(nowTicks);
    const MapTimerKind kind = mapTimerKind(spec);
    if (spec.onLongTimer) {
        if (!lastVisitTicks)
            return 0; // Original first-visit path bypasses the nonzero-visit GrayFace setup hook.
        return wrappedAdd(expandedMapTimerWord(validatedTail, kind, lastVisitTicks, nowTicks, false), mapTimerPeriod(kind));
    }
    if (kind == MapTimerKind::Day)
        return nextDailyAlarm(spec, nowTicks);
    // Ordinary year/month/week bypass the GrayFace daily hook and consume the unborrowed native clock.
    // Native float-to-seconds rounding is a separate remaining precision boundary.
    return wrappedAdd(nowTicks, mapTimerPeriod(kind));
}

int64_t fixedMapTimerNextAlarm(const MapTimerSpec &spec, int64_t alarmTicks, int64_t nowTicks) {
    requireCalendarTimer(spec);
    requireClock(nowTicks);
    if (static_cast<uint64_t>(alarmTicks) > static_cast<uint64_t>(nowTicks))
        throw std::invalid_argument("MM8 timer advance requires an already due alarm");
    const MapTimerKind kind = mapTimerKind(spec);
    if (!spec.onLongTimer && kind == MapTimerKind::Day)
        return nextDailyAlarm(spec, nowTicks);
    const int64_t next = wrappedAdd(alarmTicks, mapTimerPeriod(kind));
    return static_cast<uint64_t>(next) < static_cast<uint64_t>(nowTicks) ? wrappedAdd(nowTicks, mapTimerPeriod(kind)) : next;
}

MapTimerTail withMapTimerFiring(const MapTimerTail &tail, const MapTimerSpec &spec, int64_t nowTicks) {
    requireCalendarTimer(spec);
    requireClock(nowTicks);
    if (!spec.onLongTimer)
        throw std::invalid_argument("MM8 ordinary OnTimer has no retained last-firing word");
    return withMapTimerWord(tail, mapTimerKind(spec), static_cast<uint32_t>(nowTicks));
}

} // namespace mm8
