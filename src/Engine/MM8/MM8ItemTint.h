#pragma once

#include <optional>

#include "Engine/GameTitle.h"
#include "Library/Color/ColorTable.h"

namespace mm8 {

/** Native house-screen priority only; the shared aura path and all other title/context rules stay outside this policy. */
constexpr std::optional<Color> inventoryItemTint(GameTitle title, bool fixed, bool inHouse, bool broken, bool identified, bool highlightUnidentified) {
    const bool nativeHouse = title == GameTitle::MM8 && inHouse;
    if (nativeHouse && !fixed && !identified)
        return colorTable.Green;
    if (broken)
        return colorTable.Red;
    if (!identified && (highlightUnidentified || nativeHouse))
        return colorTable.Green;
    return std::nullopt;
}

} // namespace mm8
