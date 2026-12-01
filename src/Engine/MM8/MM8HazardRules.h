#pragma once

#include <bit>
#include <cstdint>

#include "Core/Time/Time.h"

namespace mm8 {

/** Native damage timer stores the low32 bits of now+64 for water, now+128 for lava, then compares signed32. */
inline Time nextHazardDamageDeadline(Time now, bool lava) {
    const uint32_t deadline = static_cast<uint32_t>(now.ticks()) + (lava ? 128u : 64u);
    return Time::fromTicks(std::bit_cast<int32_t>(deadline));
}

} // namespace mm8
