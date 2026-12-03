#pragma once

#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "Engine/MM8/MM8AppearanceScene.h"

namespace mm8 {

inline constexpr Sizei appearancePaperdollCanvas(173, 378);
inline constexpr Recti appearancePaperdollClip(0, 0, 173, 344);

struct AppearanceRasterLayer {
    int imageIndex = -1;
    Pointi position;
    int inventoryIndex = -1;
    std::optional<Recti> hitRect;
};

struct AppearanceRaster {
    std::vector<RgbaImage> images; // Identical source/placement projections share one owned tile.
    std::vector<AppearanceRasterLayer> layers;
};

using AppearanceInventoryIcon = std::function<RgbaImageView(int nativeItem)>;

/**
 * Fit the logical canvas uniformly into MM8's figure scene, centering rounded pixel bounds. Projected pixels use
 * nearest source pixel centers and are cropped before allocation. Explicit thumbnails preserve icon proportions.
 * Every required body pose and displayed item retains visible pixels inside the native figure viewport. Clipped
 * layers leave no hit target. A bounded alternate clip supports the full creation canvas. Inventory picking keeps
 * its native viewport regardless of drawing clip. Missing icons refuse through the callback. No GPU/global access.
 */
AppearanceRaster rasterizeAppearanceScene(const AppearanceScene &scene, const AppearanceInventoryIcon &icons,
    Recti clip = appearancePaperdollClip);

/** The image views can borrow the exact tiles after their storage moves into GraphicsImage ownership. */
int appearanceRasterItemAt(std::span<const AppearanceRasterLayer> layers, std::span<const RgbaImageView> images,
    Pointi point);

} // namespace mm8
