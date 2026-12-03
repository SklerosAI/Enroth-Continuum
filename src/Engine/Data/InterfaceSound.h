#pragma once

#include <cassert>

#include "Engine/Data/SoundEnums.h"

/**
 * Interface cues that MM8 renumbered. Callers name the cue and `AudioPlayer` picks the title's sound id, so a raw
 * `SoundId` passed to playback is always a native id.
 */
enum class InterfaceSound {
    INTERFACE_SOUND_GOLD,
    INTERFACE_SOUND_START_TURN_BASED,
    INTERFACE_SOUND_END_TURN_BASED,
    INTERFACE_SOUND_OPEN_CHEST,
    INTERFACE_SOUND_DRINK,
    INTERFACE_SOUND_EAT,
    INTERFACE_SOUND_OPEN_BOOK,
    INTERFACE_SOUND_CLOSE_BOOK,
    INTERFACE_SOUND_TURN_PAGE_UP,
    INTERFACE_SOUND_TURN_PAGE_DOWN,
    INTERFACE_SOUND_FIZZLE,
    INTERFACE_SOUND_QUEST,
};
using enum InterfaceSound;

/**
 * @param sound                         Interface cue.
 * @return                              The cue's sound id in MM6 and MM7.
 */
constexpr SoundId vanillaInterfaceSound(InterfaceSound sound) {
    switch (sound) {
    case INTERFACE_SOUND_GOLD: return SOUND_gold01;
    case INTERFACE_SOUND_START_TURN_BASED: return SOUND_StartTurnBasedMode;
    case INTERFACE_SOUND_END_TURN_BASED: return SOUND_EndTurnBasedMode;
    case INTERFACE_SOUND_OPEN_CHEST: return SOUND_openchest0101;
    case INTERFACE_SOUND_DRINK: return SOUND_drink;
    case INTERFACE_SOUND_EAT: return SOUND_eat;
    case INTERFACE_SOUND_OPEN_BOOK: return SOUND_openbook;
    case INTERFACE_SOUND_CLOSE_BOOK: return SOUND_closebook;
    case INTERFACE_SOUND_TURN_PAGE_UP: return SOUND_TurnPage1;
    case INTERFACE_SOUND_TURN_PAGE_DOWN: return SOUND_TurnPage2;
    case INTERFACE_SOUND_FIZZLE: return SOUND_fizzle;
    case INTERFACE_SOUND_QUEST: return SOUND_quest;
    }
    assert(false);
    return SOUND_Invalid;
}
