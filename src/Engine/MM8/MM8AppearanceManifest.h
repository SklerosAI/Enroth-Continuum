#pragma once

#include <functional>
#include <string_view>

#include "Engine/MM8/MM8AppearanceCatalog.h"

class Blob;
class FileSystem;

namespace mm8 {

inline constexpr std::string_view appearanceManifestPath = "mods/mm8/appearances.json";

/** Selected renderer contracts, independent of authored recipes and an appearance's native wire shadow. */
using AppearanceRequirementsProvider = std::function<AppearanceModelRequirements(const AppearanceModelRef &, int nativeTemplate)>;

/**
 * Strict version1/game:"mm8" manifest and PNG materialization. Input is bounded to 1 MiB/depth32 with no duplicate
 * or unknown properties. Assets use canonical relative PNG paths under mods/mm8/appearances, separate from IDs.
 * Referenced missing files require optional:true and a usable declared fallback. Malformed present images refuse.
 * Encoded images are bounded to 4 MiB each/64 MiB total and decoded pixels to 64 MiB, checked before allocation.
 * Returns only a fully copied, validated catalog. Does not publish live resources, character or save bindings.
 * The FileSystem caller owns physical root/symlink policy; lexical path validation does not resolve OS links.
 */
AppearanceCatalog parseAppearanceCatalog(const Blob &manifest, const FileSystem &files, GameTitle title,
    const AppearanceRequirementsProvider &requirements);

/** Missing manifest means native-only. Present non-file, oversized or malformed input refuses; IO errors propagate. */
AppearanceCatalog loadAppearanceCatalog(const FileSystem &files, GameTitle title, const AppearanceRequirementsProvider &requirements);

} // namespace mm8
