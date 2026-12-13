#pragma once

#include <span>
#include <vector>

#include "Engine/MM8/MM8PromotionBindings.h"

namespace mm8 {

/**
 * Adds exact built-in Dragoon participants to every compiled initial/follow-up site of the eight native families.
 * Only the Knight family promotes the base Dragoon along its explicit edge. All other roles are honorary.
 * Copies authored scopes/other participants; reserved Dragoon source IDs cannot be supplied by authors.
 * This pure definition merge grants no live NPC, dialogue, quest execution or generic SetClass authority.
 */
std::vector<PromotionQuestBindingDefinition> dragoonPromotionBindings(
    std::span<const PromotionQuestBindingDefinition> authored = {}, const EvtProgram *selectedProgram = nullptr);

} // namespace mm8
