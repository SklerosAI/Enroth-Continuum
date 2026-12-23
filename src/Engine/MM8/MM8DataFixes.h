#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

#include "Library/Image/Image.h"

namespace mm8 {
inline constexpr std::string_view necromancersGuildFurnitureBitmap = "images/mm8-necromancers-guild-furniture.png";

/** Embedded plaster bitmap that `gameplay.fix_mm8_necromancers_guild_slit` draws the slit in d19 with. */
inline constexpr std::string_view necromancersGuildSlitBitmap = "images/mm8-necromancers-guild-slit.png";

/** Recognized original data only. Unknown, modified and already patched data remain byte-for-byte as supplied. */
std::optional<std::string> patchedDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                         bool juggernautRadius, bool trashPerception);

/**
 * Removes a frame of one colour drawn around a tiling bitmap. Every edge pixel of that colour takes the colour of its
 * neighbour one pixel inward, diagonally inward at the corners. All other pixels are left alone.
 *
 * @param image                         Palette indices of the bitmap, at least 3x3.
 * @param frameIndex                    Palette index of the frame colour.
 */
void removeEdgeFrame(GrayscaleImage *image, uint8_t frameIndex);

/**
 * Removes the black frame drawn around the recognized original MM8 `voltylX` bitmap, see `removeEdgeFrame()`.
 * Unknown, modified and already patched bitmaps remain as supplied.
 *
 * @param title                         Title whose `bitmaps.lod` the bitmap comes from.
 * @param filename                      Name of the bitmap, case-insensitive.
 * @param original                      The bitmap's `bitmaps.lod` entry, as stored.
 * @param image                         Decoded palette indices of that entry, corrected in place.
 * @return                              Whether the bitmap was recognized and corrected.
 */
bool fixVoltylBorder(GameTitle title, std::string_view filename, std::string_view original, GrayscaleImage *image);

/**
 * Sets the 15 pale pixels along the right edge of the food basket in MM8's `scoreBG` to palette index 0. They showed as
 * a light fringe against the darker top bar. All other pixels are left alone.
 *
 * @param image                         Palette indices of the bitmap, 170x23.
 */
void removeScoreBackgroundFringe(GrayscaleImage *image);

/**
 * Removes the pale fringe from the recognized original MM8 `scoreBG` icon, see `removeScoreBackgroundFringe()`.
 * Unknown, modified and already patched icons remain as supplied.
 *
 * @param title                         Title whose `icons.lod` the icon comes from.
 * @param filename                      Name of the icon, case-insensitive.
 * @param original                      The icon's `icons.lod` entry, as stored.
 * @param image                         Decoded palette indices of that entry, corrected in place.
 * @return                              Whether the icon was recognized and corrected.
 */
bool fixScoreBackground(GameTitle title, std::string_view filename, std::string_view original, GrayscaleImage *image);
} // namespace mm8
