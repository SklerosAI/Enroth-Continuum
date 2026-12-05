#pragma once

#include <cstddef>

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"
#include "Library/Geometry/Size.h"

// MM8-Rel.exe 0x4CAB82..0x4CB253: eight visible cards, scrolled one two-character row at a time.
inline constexpr size_t mm8InnVisibleOffers = 8;
inline constexpr size_t mm8InnScrollStride = 2;
inline constexpr Sizei mm8InnOfferSize(63, 73);
inline constexpr Pointi mm8InnBackgroundPosition(0, 23);
inline constexpr Pointi mm8InnSeparatorPosition(459, 21);
inline constexpr Pointi mm8InnPreviousPosition(8, 45);
inline constexpr Pointi mm8InnNextPosition(8, 324);
inline constexpr Pointi mm8InnHirePosition(520, 380);
inline constexpr Pointi mm8InnExitPosition(520, 450);

inline constexpr Pointi mm8InnOfferPosition(size_t visibleIndex) {
    return {32 + 65 * static_cast<int>(visibleIndex % 2), 46 + 75 * static_cast<int>(visibleIndex / 2)};
}

inline constexpr Pointi mm8InnSelectionPosition(size_t visibleIndex) {
    return {30 + 65 * static_cast<int>(visibleIndex % 2), 44 + 75 * static_cast<int>(visibleIndex / 2)};
}

// Inspection and configured-recruit actions extend the native view, below its summary/biography text.
inline constexpr Recti mm8InnInspectRect(192, 340, 112, 24);
inline constexpr Recti mm8InnDismissRect(312, 340, 144, 24);
inline constexpr Recti mm8InnConfiguredRect(192, 313, 264, 22);
