#pragma once

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

// Original MM8: draw 0x4205AF and constructor 0x4D33EB. The ordinary party HUD remains below y367.
inline constexpr Recti mm8ChestPanel(8, 23, 460, 344);
inline constexpr Recti mm8ChestItemArea(7, 23, 461, 344);
inline constexpr Pointi mm8ChestRightPanelPosition(469, 0);
inline constexpr Pointi mm8ChestIconFramePosition(517, 34);
inline constexpr Pointi mm8ChestIconPosition(521, 38);
inline constexpr Recti mm8ChestExitRect(514, 310, 83, 30);
inline constexpr Recti mm8ChestRerollRect(500, 260, 112, 30);
inline constexpr Recti mm8ChestPageRect(500, 222, 112, 30);

// Shared test/fixture callers pass native pixels directly. Chest art, item icons and mouse input have no zoom.
constexpr Pointi mm8ChestScreenPoint(Pointi native) {
    return native;
}
