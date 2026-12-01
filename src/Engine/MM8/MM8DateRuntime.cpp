#include "MM8DateRuntime.h"

#include <limits>

#include "Utility/Exception.h"

static constexpr int64_t maximumDateTicks = ((int64_t{INT32_MAX} + 1) * 128 - 1) / 30;

static int32_t nativeDateSeconds(int64_t ticks) {
    if (ticks < 0 || ticks > maximumDateTicks)
        throw Exception("MM8 date evaluation exceeds native signed32 calendar seconds");
    // Native FILD64*exact0.234375 then truncation; this supported range has an exact integer numerator.
    return static_cast<int32_t>(ticks * 30 / 128);
}

struct NativeDateCalendar {
    int minutePlusOne;
    int hourPlusOne;
    int dayPlusOne;
    int weekPlusOne;
    int monthPlusOne;
    uint32_t fullYearPlusOne;
};

static NativeDateCalendar nativeDateCalendar(int32_t seconds) {
    const int minutes = seconds / 60;
    const int hours = minutes / 60;
    const int days = hours / 24;
    return {minutes % 60 + 1, hours % 24 + 1, days % 28 + 1, (days / 7) % 4 + 1,
            (days / 28) % 12 + 1, static_cast<uint32_t>(days / 336 + 1173)};
}

MM8DateRuntime::MM8DateRuntime(GameTitle title, const MM8DateSchedule &schedule) : _schedule(schedule) {
    if (title != GameTitle::MM8 || schedule.count < 0 || schedule.count > 9)
        throw Exception("MM8 date runtime requires the native title and producer count0..9");
    for (size_t row = 0; row < count(); ++row)
        if (_schedule.records[row].enabled)
            (void)nativeDateSeconds(_schedule.records[row].lastFiringTicks);
}

MM8DateRuntime MM8DateRuntime::fresh(GameTitle title) { return MM8DateRuntime(title, makeFreshMM8DateSchedule()); }

bool MM8DateRuntime::registerTrigger(const MM8DateRegistration &registration) {
    if (registration.idByte > UINT8_MAX || registration.fullYearPlusOne > UINT16_MAX ||
        registration.eventId > UINT16_MAX || registration.triggerStep > UINT8_MAX)
        throw Exception("MM8 date registration identity/year/step does not fit native source widths");
    for (uint32_t operand : registration.dateOperands)
        if (operand > UINT8_MAX)
            throw Exception("MM8 date registration calendar operand does not fit native byte storage");
    if (count() >= 9)
        return false;
    auto &destination = _schedule.records[count()];
    const uint32_t nativeId = 0x3D00 + registration.idByte;
    int64_t last = 0;
    for (size_t row = 0; row < count(); ++row) {
        if (_schedule.records[row].id == nativeId) {
            last = _schedule.records[row].lastFiringTicks;
            break;
        }
    }
    // No remaining fallible operation: publish exactly the native registration-owned fields.
    destination.lastFiringTicks = last;
    destination.id = nativeId;
    destination.yearPlusOne = registration.fullYearPlusOne;
    destination.eventId = registration.eventId;
    destination.triggerStep = registration.triggerStep;
    for (size_t i = 0; i < 4; ++i)
        destination.dateOperands[i] = static_cast<uint8_t>(registration.dateOperands[i]);
    destination.enabled = 0;
    destination.enableAfter = registration.enableAfter;
    ++_schedule.count;
    return true;
}

void MM8DateRuntime::enable(uint32_t nativeId, bool on) {
    for (size_t row = 0; row < count(); ++row) {
        auto &record = _schedule.records[row];
        if (record.id == nativeId) {
            if (on)
                (void)nativeDateSeconds(record.lastFiringTicks);
            record.enabled = on;
            return;
        }
    }
    throw Exception("MM8 date enable references a missing timer ID");
}

static bool nativeDatePredicate(MM8DateScheduleRecord *record, int64_t ticks) {
    const auto now = nativeDateCalendar(nativeDateSeconds(ticks));
    const int oldMinutePlusOne = (nativeDateSeconds(record->lastFiringTicks) / 60) % 60 + 1;
    const auto &date = record->dateOperands;
    const auto after = [&] { return record->enableAfter == 1; };
    // The native routine does not treat each zero as an independent wildcard. A specified higher component
    // forces comparisons of the lower components, even when those operands are zero.
    if (record->yearPlusOne || date[3]) {
        if (record->yearPlusOne) {
            if (now.fullYearPlusOne > record->yearPlusOne)
                return after();
            if (now.fullYearPlusOne != record->yearPlusOne)
                return false;
        }
        if (now.monthPlusOne > date[3])
            return after();
        if (now.monthPlusOne != date[3])
            return false;
        if (now.weekPlusOne > date[2])
            return after();
        if (now.weekPlusOne != date[2])
            return false;
    } else if (!date[2]) {
        if (date[1]) {
            if (now.dayPlusOne > date[1])
                return after();
            if (now.dayPlusOne != date[1])
                return false;
        } else if (!date[0]) {
            return false;
        }
        if (now.hourPlusOne > date[0])
            return after();
        if (now.hourPlusOne != date[0])
            return false;
        if (now.minutePlusOne > 1)
            return after();
        if (oldMinutePlusOne == 1)
            return false;
        record->lastFiringTicks = ticks;
        return true;
    } else {
        if (now.weekPlusOne > date[2])
            return after();
        if (now.weekPlusOne != date[2])
            return false;
    }
    if (now.dayPlusOne > date[1])
        return after();
    if (now.dayPlusOne != date[1])
        return false;
    if (now.hourPlusOne > date[0])
        return after();
    if (now.hourPlusOne != date[0])
        return false;
    // Native49DBCD compares current minute+1 against ZERO, not1. With supported nonnegative time this
    // reaches EnableAfter; do not invent recurring/yearly semantics for an otherwise unreachable update path.
    return after();
}

std::optional<MM8DateFiring> MM8DateRuntime::takeDue(size_t physicalRow, int64_t playingTicks) {
    if (physicalRow >= count())
        throw Exception("MM8 date evaluation references a missing physical row");
    auto &record = _schedule.records[physicalRow];
    if (!record.enabled)
        return std::nullopt;
    // The predicate validates all consumed arithmetic before its only possible timestamp write.
    if (!nativeDatePredicate(&record, playingTicks))
        return std::nullopt;
    return MM8DateFiring{record.eventId, record.triggerStep};
}
