#pragma once

#include "Engine/GameTitle.h"

class FileSystem;
class LodReader;

namespace mm6 {

/**
 * Replaces existing Games entries from owner-provided `*.games.lod` files under `data/`. Later case-insensitively sorted
 * archive names take precedence. The base directory names and numeric indices stay unchanged.
 *
 * @param games                         Open base Games archive.
 * @param data                          Owner's data filesystem.
 * @param title                         Running title.
 * @param enabled                       Whether the data-correction policy is enabled.
 */
void applyGameArchives(LodReader *games, const FileSystem &data, GameTitle title, bool enabled);

} // namespace mm6
