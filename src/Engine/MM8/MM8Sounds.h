#pragma once

#include <cassert>
#include <utility>

#include "Engine/Data/InterfaceSound.h"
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
    case INTERFACE_SOUND_TURN_PAGE_UP: return static_cast<SoundId>(137);
    case INTERFACE_SOUND_TURN_PAGE_DOWN: return static_cast<SoundId>(138);
    case INTERFACE_SOUND_FIZZLE: return static_cast<SoundId>(136);
    case INTERFACE_SOUND_QUEST: return static_cast<SoundId>(205);
    }
    assert(false);
    return SOUND_Invalid;
}

/**
 * MM8's dsounds.bin moves MM7's Arcomage block, `SOUND_bricks_down` to `SOUND_wall_up`, down by three.
 *
 * @param sound                         Arcomage sound as MM7 numbers it.
 * @return                              The sound's id in MM8.
 */
constexpr SoundId nativeArcomageSound(SoundId sound) {
    assert(sound >= SOUND_bricks_down && sound <= SOUND_wall_up);
    return static_cast<SoundId>(std::to_underlying(sound) - 3);
}

} // namespace mm8
