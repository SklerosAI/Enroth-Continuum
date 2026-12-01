#pragma once

#include <cstdint>

class Blob;
class Timer;

/** Ten native DWORDs, including unknown+18 and opaque prior-process platform timestamps. */
struct MM8SessionClock {
    uint32_t ready = 0;
    uint32_t paused = 0;
    uint32_t turnBased = 0;
    uint32_t platformTicks = 0;
    uint32_t pauseTicks = 0;
    uint32_t turnBasedTicks = 0;
    uint32_t unknown18 = 0;
    uint32_t frameDelta = 0;
    uint32_t fixedPointBits = 0;
    uint32_t totalElapsedTicks = 0;
    bool operator==(const MM8SessionClock &) const = default;
};

/** Exact40-byte lossless raw storage. These functions do not validate or normalize flags or process-local fields. */
void deserialize(const Blob &src, MM8SessionClock *dst);
void serialize(const MM8SessionClock &src, Blob *dst);

/** Proven static zero-fill plus native ready initialization. No running Timer's accumulated time is inferred here. */
MM8SessionClock makeFreshMM8SessionClock();

/** Canonical flags only. Restore detached simulation time paused/realtime, discarding all stale process timing. */
void applyMM8SessionClock(const MM8SessionClock &src, Timer *dst);

/**
 * Explicit port-rebase policy: ready1/paused1/turn0, platform snapshots/frame/fixedpoint0, current checkedu32 total.
 * Retains original unknown+18 only. Does not tick, sample a platform clock, change source pause state, or draw RNG.
 */
MM8SessionClock captureMM8SessionClockPortRebased(const Timer &src, const MM8SessionClock &original);
