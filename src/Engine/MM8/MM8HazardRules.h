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

/**
 * @param deadline                      Deadline from `nextHazardDamageDeadline`.
 * @param now                           Current playing time.
 * @return                              Whether the party takes its next hazard damage. Only the low32 bits of both
 *                                      count, so the cadence holds once playing time passes 2^31 ticks. A deadline
 *                                      further ahead than one interval is stale and is due.
 */
inline bool hazardDamageDue(Time deadline, Time now) {
    const int32_t ahead = std::bit_cast<int32_t>(static_cast<uint32_t>(deadline.ticks()) - static_cast<uint32_t>(now.ticks()));
    return ahead < 0 || ahead > 128;
}

/**
 * @offset 0x483842
 *
 * @param water                         Whether the terrain tile is water.
 * @param burning                       Whether the terrain tile burns.
 * @param waterWalk                     Whether this floor probe honors Water Walk.
 * @param levitates                     Whether a party member levitates.
 * @return                              Native liquid offset, including flat terrain. Burning ignores Water Walk.
 */
inline int outdoorPartyFloorOffset(bool water, bool burning, bool waterWalk, bool levitates) {
    if (!burning && (!water || waterWalk))
        return 0;
    return levitates ? 20 : -60;
}

/**
 * @offset 0x476C22
 *
 * One axis of an outdoor step over liquid terrain. Water Walk carries the party over every liquid tile but a burning
 * one, Levitate carries it over all of them.
 *
 * @param flying                        Whether the party flies.
 * @param closeToGround                 Whether the party is within 32 units of the ground.
 * @param waterWalk                     Whether an active, paid for Water Walk carries the party.
 * @param levitates                     Whether a party member levitates.
 * @param targetBurns                   Whether the tile the step reaches burns.
 * @param currentOnLand                 Whether the party stands on a dry tile.
 * @param targetOnLand                  Whether the tile the step reaches is dry.
 * @param[out] inLiquid                 Set to whether the party stands in a liquid that hurts it.
 * @return                              Whether the party may take the step.
 */
inline bool outdoorLiquidStepAllowed(bool flying, bool closeToGround, bool waterWalk, bool levitates, bool targetBurns,
                                     bool currentOnLand, bool targetOnLand, bool *inLiquid) {
    *inLiquid = false;
    if (flying || !closeToGround || levitates || (waterWalk && !targetBurns))
        return true;
    if (currentOnLand)
        return targetOnLand;
    *inLiquid = true;
    return true;
}

} // namespace mm8
