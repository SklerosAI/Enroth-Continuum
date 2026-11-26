#pragma once

#include "Engine/Party.h"

namespace mm6 {

/**
 * Hurts a party that stands on the floor under it at the start of a frame after a fall of more than 512 units. A fall
 * that ends on rising ground leaves the party below the ground there, and this is where it lands.
 *
 * @offset 0x464F85
 * @param groundLevel                   One above the floor under the party.
 * @param featherFall                   Whether the party takes no fall damage.
 */
inline void hurtPartyLandedAtFrameStart(int groundLevel, bool featherFall) {
    const int fall = pParty->uFallStartZ - pParty->pos.z;
    if (!featherFall && pParty->pos.z <= groundLevel && fall > 512)
        pParty->giveFallDamage(fall);
}

/**
 * Lands a party that its move took below the floor it stood over at the start of the frame. It lands one above that
 * floor, not on the ground at its new position, and its fall is measured down to where the move left it.
 *
 * @offset 0x4668E2
 * @param groundLevel                   One above the floor under the party at the start of the frame.
 * @param fallenZ                       Height the move left the party at.
 * @param featherFall                   Whether the party takes no fall damage.
 */
inline void landPartyOnFrameStartFloor(int groundLevel, float fallenZ, bool featherFall) {
    const int fall = pParty->uFallStartZ - fallenZ;
    pParty->velocity.z = 0;
    pParty->pos.z = groundLevel;
    if (!featherFall && fall > 512)
        pParty->giveFallDamage(fall);
    pParty->uFallStartZ = fallenZ;
}

} // namespace mm6
