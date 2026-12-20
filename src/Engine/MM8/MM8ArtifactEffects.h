#pragma once

#include <optional>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm8 {
struct ArtifactAttributeRule {
    int flat = 0;
    int independent = 0;
    std::optional<Skill> halfSkill;
};

// Native500-based switch at GOG490954. Half-rank sources replace the separate half-skill pool.
ArtifactAttributeRule artifactAttributeRule(ItemId id, Attribute attribute);

struct ArtifactDamageRule {
    DamageType type;
    int minimum;
    int randomBound; // Zero means fixed damage and consumes no RNG draw.
    bool drainsHealth = false;
};

// GOG438403..43849B. GF2.5.7 expands three upper endpoints and corrects Elderaxe's school.
std::optional<ArtifactDamageRule> artifactDamageRule(ItemId id, bool fixedRanges, bool fixedElderaxe);

// Selected weapon only, not every worn artifact. GOG48F557..48F585.
bool weaponHasNativeSwift(ItemId id);
} // namespace mm8
