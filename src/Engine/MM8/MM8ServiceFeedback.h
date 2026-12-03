#pragma once

#include "Engine/Data/SoundEnums.h"

namespace mm8 {

/** Native temple healing cue, selected by MM8-Rel.exe at 0x4B8186. MM7's numeric identity names an MM8 ambient sound. */
inline constexpr SoundId kTempleHealingSound = static_cast<SoundId>(135);

/** Native interrupted-rest warning, selected by MM8-Rel.exe at 0x432538. */
inline constexpr SoundId kRestEncounterSound = static_cast<SoundId>(160);

} // namespace mm8
