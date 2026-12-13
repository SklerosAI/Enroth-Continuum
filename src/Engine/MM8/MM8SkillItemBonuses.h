#pragma once

#include <algorithm>
#include <optional>
#include <utility>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm8 {
/** Native standard skill enchantments16..23 use their largest functional source, not a sum. */
constexpr std::optional<Skill> standardSkillItemAttribute(Attribute attribute) {
    switch (attribute) {
    case ATTRIBUTE_SKILL_ALCHEMY: return SKILL_ALCHEMY;
    case ATTRIBUTE_SKILL_STEALING: return SKILL_STEALING;
    case ATTRIBUTE_SKILL_TRAP_DISARM: return SKILL_TRAP_DISARM;
    case ATTRIBUTE_SKILL_ITEM_ID: return SKILL_ITEM_ID;
    case ATTRIBUTE_SKILL_MONSTER_ID: return SKILL_MONSTER_ID;
    case ATTRIBUTE_SKILL_ARMSMASTER: return SKILL_ARMSMASTER;
    case ATTRIBUTE_SKILL_DODGE: return SKILL_DODGE;
    case ATTRIBUTE_SKILL_UNARMED: return SKILL_UNARMED;
    default: return std::nullopt;
    }
}

/** Bounded native517 effects only; Bow has its separately owned native lookup. Other artifact rules stay open. */
constexpr int native517SkillBonus(ItemId item, Attribute attribute) {
    return std::to_underlying(item) == 517 &&
        (attribute == ATTRIBUTE_SKILL_TRAP_DISARM || attribute == ATTRIBUTE_SKILL_ARMSMASTER) ? 8 : 0;
}

struct SkillItemBonusPool {
    int ordinary = 0;
    int artifact = 0;

    constexpr void addOrdinary(int strength) { ordinary = std::max(ordinary, strength); }
    constexpr void addArtifact(int strength, bool independentArtifactDelta = false) {
        if (independentArtifactDelta)
            artifact += strength;
        else
            ordinary += strength; // Native ordered fold; a later standard source can replace this pool.
    }
    constexpr int total() const { return ordinary + artifact; }
};
} // namespace mm8
