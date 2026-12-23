#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "Engine/GameTitle.h"

#include "Library/Image/Palette.h"

namespace mm8 {
/**
 * One step of a palette recolour. It selects palette entries by their HSV values and index, then changes the selected
 * entries. Hue is in degrees, saturation and value are in [0, 1]. The defaults select every entry and change nothing.
 */
struct PaletteRecolourRule {
    double minSaturation = 0;
    double maxSaturation = 1;
    double minValue = 0;
    double maxValue = 1;
    double hueLow = 0; // When `hueLow > hueHigh` the hue band wraps past 360.
    double hueHigh = 360;
    int firstIndex = 0;
    int lastIndex = 255;
    std::optional<double> hue; // Replaces the hue of a selected entry before `hueShift` is added.
    double hueShift = 0;
    double saturationScale = 1;
    double saturationOffset = 0;
    double valueScale = 1;
    double valueOffset = 0;
    bool stop = false; // The entries this rule selects are left out of every later rule.
};

/**
 * Recolours palette entries 1 to 255 in HSV. The rules run in order over all entries, and each one sees the result of
 * the ones before it. Saturation and value are clamped to [0, 1], and hue wraps at 360. Entry 0 is copied unchanged.
 * The arithmetic follows Python's `colorsys` in double precision.
 *
 * @param palette                       Palette to recolour.
 * @param rules                         Rules to run, in order.
 * @return                              The recoloured palette.
 */
Palette recolourPalette(const Palette &palette, std::span<const PaletteRecolourRule> rules);

/**
 * Computes our recolour of the A, B and C variants of the MM8 monster families that shared a palette or looked alike.
 * A family is recoloured only when every original palette it starts from is recognized and the install leaves its
 * palette ids and sprite frames as MM8 ships them, so palettes and frames a mod supplies remain as supplied.
 *
 * @param title                         Title whose `bitmaps.lod` the palettes come from.
 * @param frameTable                    The decompressed `dsft.bin` of the install.
 * @param originalPalette               Returns the palette with the given id as `bitmaps.lod` stores it, or
 *                                      `std::nullopt` if there is none.
 * @return                              The recoloured palettes by palette id. A variant's palette id is its sprite
 *                                      number. Empty for titles other than MM8, and for a frame table that is cut short.
 */
std::unordered_map<int, Palette> monsterPalettes(GameTitle title, std::string_view frameTable,
                                                 const std::function<std::optional<Palette>(int)> &originalPalette);

/**
 * Points the sprite frames of each monster variant that `monsterPalettes()` gave a new palette id at that id. Only the
 * frames of the variant's own sprite groups that still name its original palette change.
 *
 * @param title                         Title whose `dsft.bin` this is.
 * @param filename                      Name of the table, case-insensitive.
 * @param original                      The decompressed `dsft.bin`.
 * @param palettes                      Result of `monsterPalettes()`.
 * @return                              The changed table, or `std::nullopt` if nothing changed.
 */
std::optional<std::string> repointMonsterFrames(GameTitle title, std::string_view filename, std::string_view original,
                                                const std::unordered_map<int, Palette> &palettes);
} // namespace mm8
