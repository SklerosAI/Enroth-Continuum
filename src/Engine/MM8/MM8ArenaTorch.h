#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include "Engine/Data/DecorationData.h"
#include "Engine/Graphics/Sprites.h"

#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"

#include "Utility/System/Path.h"

struct DecorationTable;

namespace mm8 {
inline constexpr std::string_view arenaTorchName = "torch01"; // The Arena places 31, MM8's decoration list has none.
inline constexpr std::string_view arenaTorchSpritePrefix = "mm7/"; // Sprite names that MM7's sprites.lod serves.

/** MM7's `torch01` wall torch, read in place from an original MM7 installation. */
struct ArenaTorch {
    DecorationData decoration; // Its `uSpriteID` indexes `frames`.
    std::vector<SpriteFrame> frames; // Texture names start with `arenaTorchSpritePrefix`.
    int paletteId = 0; // MM7's id for `palette`, which every frame names.
    Palette palette;
    LodReader sprites; // MM7's sprites.lod.
};

/**
 * @param root                          MM7 installation folder, the one that holds `data/`.
 * @return                              MM7's wall torch, with its animation frames, palette and sprites.
 * @throws Exception                    If the installation lacks the decoration, a frame image or the palette.
 */
std::unique_ptr<ArenaTorch> loadArenaTorch(PathView root);

/**
 * Appends the torch to MM8's tables, so that the Arena's `torch01` placements and sprite lookups by name resolve to
 * it. Tables that already define `torch01` stay as they are.
 *
 * @param torch                         Torch to add.
 * @param decorations                   MM8's decoration table.
 * @param frames                        MM8's sprite frame table.
 */
void addArenaTorch(const ArenaTorch &torch, DecorationTable *decorations, SpriteFrameTable *frames);
} // namespace mm8
