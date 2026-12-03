#pragma once

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

/** Selected native character panels share the top-bar offset, independently of their content columns. */
inline constexpr Pointi mm8CharacterPanelPosition(0, 23);
inline constexpr Pointi mm8StatsHeaderPosition(16, 33);
inline constexpr Recti mm8StatsClassHintRect(24, 33, 241, 19);
inline constexpr Pointi mm8SkillsHeaderPosition(16, 34);
inline constexpr Recti mm8SkillsHeaderHintRect(16, 34, 440, 19);
inline constexpr Pointi mm8AwardsHeaderPosition(16, 34);
inline constexpr Recti mm8AwardsTextRect(16, 63, 415, 290);
inline constexpr Pointi mm8AwardsUpPosition(434, 64);
inline constexpr Pointi mm8AwardsDownPosition(434, 311);
inline constexpr Recti mm8AwardsScrollRect(434, 78, 16, 229);
