#pragma once

#include <array>
#include <optional>

#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {

/**
 * @param nativeSkill                   Skill number as MM8 data stores it, from 0 to 38.
 * @return                              The engine skill, or `std::nullopt` for the Dark Elf, Vampire and Dragon
 *                                      abilities and Regeneration, which have no engine skill yet.
 */
inline std::optional<Skill> engineSkill(int nativeSkill) {
    // MM8 inserts the three racial abilities after Dark Magic and Regeneration after Perception, and has no Diplomacy
    // or Thievery.
    static constexpr std::array<Skill, 39> skills = {
        SKILL_STAFF, SKILL_SWORD, SKILL_DAGGER, SKILL_AXE, SKILL_SPEAR, SKILL_BOW, SKILL_MACE, SKILL_BLASTER,
        SKILL_SHIELD, SKILL_LEATHER, SKILL_CHAIN, SKILL_PLATE, SKILL_FIRE, SKILL_AIR, SKILL_WATER, SKILL_EARTH,
        SKILL_SPIRIT, SKILL_MIND, SKILL_BODY, SKILL_LIGHT, SKILL_DARK, SKILL_INVALID, SKILL_INVALID, SKILL_INVALID,
        SKILL_ITEM_ID, SKILL_MERCHANT, SKILL_REPAIR, SKILL_BODYBUILDING, SKILL_MEDITATION, SKILL_PERCEPTION,
        SKILL_INVALID, SKILL_TRAP_DISARM, SKILL_DODGE, SKILL_UNARMED, SKILL_MONSTER_ID, SKILL_ARMSMASTER,
        SKILL_STEALING, SKILL_ALCHEMY, SKILL_LEARNING,
    };
    if (nativeSkill < 0 || nativeSkill >= static_cast<int>(skills.size()) || skills[nativeSkill] == SKILL_INVALID)
        return std::nullopt;
    return skills[nativeSkill];
}

} // namespace mm8
