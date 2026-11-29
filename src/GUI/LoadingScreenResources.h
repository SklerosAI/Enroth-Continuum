#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

#include "Library/Geometry/Point.h"

struct LoadingScreenResources {
    std::string background;
    std::string_view progress;
};

inline LoadingScreenResources fullscreenLoadingResources(GameTitle title, int variation) {
    if (title == GameTitle::MM6)
        return {"loading.pcx", {}};
    return {"loading" + std::to_string(variation) + ".pcx", "loadprog"};
}

struct MM6LoadingFrame {
    std::string_view texture;
    Pointi position;
};

// MM6.exe 0x438e20. The native animation advances with completed loading work, not time or RNG.
inline std::optional<MM6LoadingFrame> mm6LoadingOverlay(int current, int maximum, int fireballWidth) {
    if (maximum <= 0)
        return std::nullopt;
    current = std::clamp(current, 0, maximum);
    if (current == 0)
        return MM6LoadingFrame{"womover.pcx", {122, 151}};
    if (current == maximum)
        return MM6LoadingFrame{"demover2.pcx", {449, 56}};
    if (current == 1)
        return MM6LoadingFrame{"womover2.pcx", {122, 151}};
    if (current == maximum - 1)
        return MM6LoadingFrame{"demover.pcx", {449, 56}};
    if (maximum <= 3)
        return std::nullopt;
    const double t = static_cast<double>(current - 1) / (maximum - 3);
    return MM6LoadingFrame{"fireball", {static_cast<int>(205 + (303 - 2 * fireballWidth) * t),
                                      static_cast<int>(173 + 10 * t)}};
}
