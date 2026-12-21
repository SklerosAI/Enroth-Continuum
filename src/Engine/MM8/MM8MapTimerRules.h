#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mm8 {

/** Native MapExtra+32..55. Bits and Ceiling occupy the first eight bytes and remain opaque here. */
using MapTimerTail = std::array<uint8_t, 24>;

enum class MapTimerKind { Year, Month, Week, Day };

/** Copied EVT operands. These rules are only for calendar timers, never alternate half-minute countdowns. */
struct MapTimerSpec {
    bool onLongTimer = false;
    uint8_t eachYear = 0;
    uint8_t eachMonth = 0;
    uint8_t eachWeek = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
    uint16_t alternateHalfMinutes = 0;
};

MapTimerKind mapTimerKind(const MapTimerSpec &spec);
int64_t mapTimerPeriod(MapTimerKind kind);

/** Reads/writes the selected little-endian uint32 word without touching the other twenty bytes. */
uint32_t mapTimerWord(const MapTimerTail &tail, MapTimerKind kind);
MapTimerTail withMapTimerWord(const MapTimerTail &tail, MapTimerKind kind, uint32_t word);

/**
 * GrayFace GetPeriodicTimer. The zero-last-visit AND zero-word shortcut precedes selecting the reference clock.
 * Otherwise expands the low word by 2^32 while result+2^32 < reference, retaining strict equality.
 * first=true uses lastVisitTicks, false uses nowTicks. Negative consumed clocks refuse.
 */
int64_t expandedMapTimerWord(const MapTimerTail &tail, MapTimerKind kind, int64_t lastVisitTicks,
                             int64_t nowTicks, bool first);

/**
 * GrayFace FixTimerValidate, as a value transaction. Zero lastVisit or unsigned64 age>period resets that word
 * to low32(lastVisit). Equal age is retained. A future marker's unsigned subtraction can wrap and reset it.
 * Bits/Ceiling and unaffected words remain byte-exact. Does not validate or normalize disabled policy state.
 */
MapTimerTail validatedMapTimerTail(const MapTimerTail &tail, int64_t lastVisitTicks);

/**
 * Default-on policy only. Caller validates the map owner once before registration and gates this call.
 * Daily setup reproduces the official DLL's signed-low-dword borrow, unsigned modulo and signed comparison.
 * Ordinary year/month/week convert the clock through whole seconds as the original x87 code does, with 53-bit
 * nearest-even multiplication and truncation, keeping the native signed low 32-bit calendar fields.
 * A daily alarm may return a negative signed carrier for its native uint64 bits. Do not clamp it.
 */
int64_t fixedMapTimerFirstAlarm(const MapTimerSpec &spec, const MapTimerTail &validatedTail,
                               int64_t lastVisitTicks, int64_t nowTicks);

/**
 * Default-on calendar firing. Caller invokes this only for a due alarm. A long timer's advanced alarm equal
 * to now remains equal, while an advanced alarm strictly before now becomes now+period. The period goes through
 * the original whole-second conversion, unlike the integer periods of validation and long first setup. Daily OnTimer instead
 * recomputes its authored clock through the native passed-clock helper. No callback or owner mutation occurs here.
 */
int64_t fixedMapTimerNextAlarm(const MapTimerSpec &spec, int64_t alarmTicks, int64_t nowTicks);

/** Publishes only an OnLongTimer's low32 firing word. Caller commits it before dispatching its callback. */
MapTimerTail withMapTimerFiring(const MapTimerTail &tail, const MapTimerSpec &spec, int64_t nowTicks);

} // namespace mm8
