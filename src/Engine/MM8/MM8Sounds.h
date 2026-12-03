#pragma once

#include <cassert>

#include "Engine/Data/SoundEnums.h"

namespace mm8 {

/**
 * MM8's dsounds.bin renumbers MM7's 120-515 block. Ids are matched by sample name against the MM8 table.
 *
 * @param sound                         Interface cue.
 * @return                              The cue's sound id in MM8.
 */
constexpr SoundId nativeInterfaceSound(InterfaceSound sound) {
    switch (sound) {
    case INTERFACE_SOUND_GOLD: return static_cast<SoundId>(133);
    case INTERFACE_SOUND_START_TURN_BASED: return static_cast<SoundId>(140);
    case INTERFACE_SOUND_END_TURN_BASED: return static_cast<SoundId>(139);
    case INTERFACE_SOUND_OPEN_CHEST: return static_cast<SoundId>(141);
    case INTERFACE_SOUND_DRINK: return static_cast<SoundId>(143);
    case INTERFACE_SOUND_EAT: return static_cast<SoundId>(144);
    case INTERFACE_SOUND_OPEN_BOOK: return static_cast<SoundId>(163);
    case INTERFACE_SOUND_CLOSE_BOOK: return static_cast<SoundId>(164);
    }
    assert(false);
    return SOUND_Invalid;
}

} // namespace mm8
