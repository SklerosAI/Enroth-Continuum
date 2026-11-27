#pragma once

#include <array>

#include "Engine/MM8/MM8ClassRules.h"

namespace mm8 {

struct CreationSkillGrant {
    int item = 0;
    int nativeSpell = 0;
    bool reagent = false; // In addition to the bottle: native item 5 * (40 + random(3)).
};

/** Native post-creation skill dispatch, before item/spell numbers are translated into engine values. */
std::array<CreationSkillGrant, kSkillCount> decodeCreationItems(const Executable &exe);
const std::array<CreationSkillGrant, kSkillCount> &creationItems();

} // namespace mm8
