#pragma once

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

// The owner-requested full-screen chest zooms MM8's 460x344 panel, originally drawn at (8,23).
// Inventory cells and saved item geometry remain native. Input is mapped back before inventory lookup.
inline constexpr Recti mm8ChestPanel(8, 23, 460, 344);
inline constexpr Recti mm8ChestExitRect(540, 438, 86, 30);
inline constexpr int mm8ChestContentHeight = 438;

constexpr Pointi mm8ChestScreenPoint(Pointi native) {
    return {(native.x - mm8ChestPanel.x) * 640 / mm8ChestPanel.w,
            (native.y - mm8ChestPanel.y) * 480 / mm8ChestPanel.h};
}

constexpr Pointi mm8ChestNativePoint(Pointi screen) {
    return {(screen.x * mm8ChestPanel.w + mm8ChestPanel.w - 1) / 640 + mm8ChestPanel.x,
            (screen.y * mm8ChestPanel.h + mm8ChestPanel.h - 1) / 480 + mm8ChestPanel.y};
}

constexpr Recti mm8ChestScreenRect(Recti native) {
    const Pointi first = mm8ChestScreenPoint({native.x, native.y});
    const Pointi last = mm8ChestScreenPoint({native.x + native.w, native.y + native.h});
    return {first.x, first.y, last.x - first.x, last.y - first.y};
}
