#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "Engine/GameTitle.h"
#include "Engine/Snapshots/MM8DateSchedule.h"

struct MM8DateRegistration {
    uint32_t idByte = 0;
    // Native byte order: hour+1, day-of28+1, week-of4+1, month-of12+1. Zero has hierarchical semantics.
    std::array<uint32_t, 4> dateOperands = {};
    uint32_t fullYearPlusOne = 0;
    uint32_t eventId = 0; // Native EVT source header unsigned16, checked before append.
    uint32_t triggerStep = 0; // Native EVT source header unsigned8.
    bool enableAfter = false;
};

struct MM8DateFiring {
    uint32_t eventId = 0;
    uint32_t triggerStep = 0;
    bool operator==(const MM8DateFiring &) const = default;
};

/**
 * Pure native MM8 date bank owner, independent of periodic map timers. Copies all324 bytes, including inactive
 * rows and padding. Count0..9 is the native appendable domain despite ten allocated records. Calendar evaluation
 * supports nonnegative ticks whose native truncated seconds fit signed32; wider raw timestamps remain lossless
 * in MM8DateSchedule but refuse when enabled/evaluated. No callbacks, globals, RNG or clock sampling.
 */
class MM8DateRuntime {
 public:
    MM8DateRuntime(GameTitle title, const MM8DateSchedule &schedule);
    static MM8DateRuntime fresh(GameTitle title);

    const MM8DateSchedule &schedule() const { return _schedule; }
    size_t count() const { return static_cast<size_t>(_schedule.count); }

    /**
     * Native registration appends even duplicate IDs, copies the FIRST matching old lastFiring and disables the
     * new row. Full bank returns false unchanged; invalid input throws unchanged. Newly written native stack
     * padding is unspecified: this port explicitly retains the destination row's two opaque padding bytes.
     */
    bool registerTrigger(const MM8DateRegistration &registration);

    /** Enables/disables the FIRST matching full native ID. Missing IDs refuse instead of native null dereference. */
    void enable(uint32_t nativeId, bool on);

    /**
     * Evaluates ONE physical row and returns an owned dispatch value. Any native timestamp update is committed
     * before return. Caller dispatches immediately, then rereads count/next row: callbacks may enable later rows
     * or append new ones. Do not precollect a batch. Raw EnableAfter returns fire only when its byte equals1.
     * Retains native hierarchical comparisons and minute guards, including their non-recurring edge cases.
     * Does not increment triggerStep; the interpreter's trigger-header no-op/next-step policy is an outer owner.
     */
    std::optional<MM8DateFiring> takeDue(size_t physicalRow, int64_t playingTicks);

 private:
    MM8DateSchedule _schedule;
};
