#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

class LodReader;

namespace mm8 {
/** Corrections to recognized original MM8 maps, the GrayFace patch's chest fixes and our own. */
struct MapFixes {
    bool lostChestArtifact = false; // D1: the chest no face opens in the Prison of the Lord of Water.
    bool duplicateChests = false; // D16: Plane of Earth and Abandoned Pirate Keep chests that opened another chest.
    bool chestFrontClick = false; // D17: the front of the chest in the Church of Eep.
    bool arenaTorches = false; // The Arena's 31 torch01 wall torches, placed hidden.
};

/**
 * Applies the selected corrections to a recognized original MM8 map file. Unknown, modified and already patched files
 * remain as supplied.
 *
 * @param title                         Title whose `games.lod` the file comes from.
 * @param filename                      Name of the map file, e.g. `d46.blv`, case-insensitive.
 * @param original                      Decompressed contents of the file.
 * @param fixes                         Corrections to apply.
 * @return                              Corrected decompressed contents, or `std::nullopt` if nothing applies.
 */
std::optional<std::string> patchedMapFile(GameTitle title, std::string_view filename, std::string_view original,
                                          const MapFixes &fixes);

/**
 * Overrides the entries of an open `games.lod` that `patchedMapFile()` corrects with their corrected, compressed
 * contents.
 *
 * @param games                         Open `games.lod` reader.
 * @param title                         Title whose `games.lod` it is.
 * @param fixes                         Corrections to apply.
 */
void applyMapFixes(LodReader *games, GameTitle title, const MapFixes &fixes);
} // namespace mm8
