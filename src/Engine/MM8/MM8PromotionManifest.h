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
 * Strict version1/game:mm8 authoring, bounded to1MiB/depth32. native-house-promotions-v1 admits the audited
 * Knight/Cleric/Troll/Minotaur/Vampire/Dragon/Dark Elf families. Legacy native-knight-champion-house-v1 remains restricted to Knight.
 * Scopes and registered participant roles are explicit; no EVT, reward overrides, shadow aliases or live authority.
 * Complete selected program/form/map/NPC/resource admission belongs to loadMM8SessionPack and the copied catalog.
 */
std::vector<PromotionQuestBindingDefinition> parsePromotionQuestBindings(const Blob &manifest, GameTitle title, const EvtProgram *selectedProgram = nullptr);

/** Missing means inactive. Present malformed, oversized or non-regular inputs refuse rather than disabling a pack. */
std::vector<PromotionQuestBindingDefinition> loadPromotionQuestBindings(const FileSystem &files, GameTitle title, const EvtProgram *selectedProgram = nullptr);

} // namespace mm8
