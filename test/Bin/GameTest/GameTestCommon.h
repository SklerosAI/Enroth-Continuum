#pragma once

#include <vector>

#include "Engine/Objects/CharacterEnums.h"

struct CharacterPreset {
    Class classType;
    Race race;
};

/**
 * Sets up a battle test on Emerald Island:
 * - Moves the party in front of the bridge;
 * - Applies wizard's eye;
 * - Configures one character per entry in `presets` (class & race), killing off the rest;
 * - Chonks each configured character (level / endurance / bodybuilding) so they don't die in combat;
 * - Zeroes out luck on each configured character so that luck rolls don't randomly bump damage dealt to them.
 */
void prepareForBattleTest(const std::vector<CharacterPreset> &presets = {{CLASS_KNIGHT, RACE_GOBLIN}});

/**
 * Removes every actor from the level, and the billboards that point at them. The status line and the mouse picks read
 * the last frame's billboards before the next frame draws new ones, so a billboard left behind names a freed actor.
 */
void clearActorsForTest();
