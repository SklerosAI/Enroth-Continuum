#pragma once

#include <cstddef>

#include "Engine/MM8/MM8CannonRules.h"

struct SpriteObject;

namespace mm8 {

/** Dedicated event-only launcher. Validates selected MM8 state and copied native inputs before world/audio effects. */
int castCannonEvent(const CannonEventRequest &request);

/** Validates the supported event packet before any consumer can reach a spellbook or roster lookup. */
void requireCannonPacket(const SpriteObject &sprite);

/** Existing collision return convention: true passes an Actor contact, false stops this update. */
bool processCannonImpact(size_t spriteIndex, Pid collision);

/** A removed cannon's packet remains the deferred AoE source until its request drains. No new persisted owner. */
bool isPendingCannonSource(size_t spriteIndex);

} // namespace mm8
