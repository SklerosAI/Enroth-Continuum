#pragma once

#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8PromotionBindings.h"

class Blob;
class FileSystem;

namespace mm8 {

inline constexpr std::string_view promotionManifestPath = "mods/mm8/promotions.json";

/**
 * Strict version1/game:mm8/native-knight-champion-house-v1 authoring definitions, bounded to1MiB/depth32.
 * Scopes and registered participant roles are explicit; no EVT, reward overrides, shadow aliases or live authority.
 * Complete selected program/form/map/NPC/resource admission belongs to loadMM8SessionPack and the copied catalog.
 */
std::vector<PromotionQuestBindingDefinition> parsePromotionQuestBindings(const Blob &manifest, GameTitle title);

/** Missing means inactive. Present malformed, oversized or non-regular inputs refuse rather than disabling a pack. */
std::vector<PromotionQuestBindingDefinition> loadPromotionQuestBindings(const FileSystem &files, GameTitle title);

} // namespace mm8
