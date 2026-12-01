#pragma once

#include <cstddef>
#include <span>

#include "Library/Geometry/Vec.h"

struct Party;
struct SpriteObject;
struct ObjectTable;

namespace mm8 {

/** Native EVT66 operands after the original byte assembly, not an arbitrary velocity vector. */
void specialJump(int yaw, int pitch, int speed);
/** Clears the flag/index only; the independent sprite continues its ordinary lifecycle. */
void releaseSpriteCarrier(Party *party);
/** Release only when this is the currently carried sprite. Other projectiles cannot cancel a jump. */
void releaseSpriteCarrierFor(size_t spriteIndex);
/** Native end-of-party-movement follow. No copied character or actor owner is created. */
void followSpriteCarrier();
/** Checks an active current-map index/type/descriptor before consuming it. Inactive metadata stays opaque. */
void validateSpriteCarrier(const Party &party, std::span<const SpriteObject> sprites, const ObjectTable &objects);

} // namespace mm8
