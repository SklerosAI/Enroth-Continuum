#pragma once

#include "Library/Geometry/Vec.h"

namespace mm8 {
/**
 * Native aim origin for an occupied zero-based slot0..4. This is neither a retained/world PID nor a projectile
 * launch origin. Height retains the caller's already selected third/half-height policy and native integer division.
 * Invalid slots throw; pending-caster/occupancy admission remains the caller's responsibility.
 */
Vec3f spellAimOrigin(Vec3f partyPosition, int partyHeight, int viewYaw, int occupiedSlot);
} // namespace mm8
