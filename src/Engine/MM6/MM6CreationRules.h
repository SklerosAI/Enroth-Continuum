#pragma once

#include <array>
#include <cstdint>

#include "Engine/Objects/CharacterEnums.h"

class Character;

namespace mm6 {

class Executable;

inline constexpr int kNativeClassCount = 18;
inline constexpr int kClassCount = 21;
inline constexpr int kNativeClassFamilyCount = 6;
inline constexpr int kClassFamilyCount = 7;
inline constexpr int kClassTiers = 3;
inline constexpr int kSkillCount = 31;
inline constexpr int kAttributeCount = 7;

enum class ManaAttribute {
    None,
    Personality,
    Intellect,
    Both
};

inline constexpr bool isValidClass(int classId) {
    return classId >= 0 && classId < kClassCount;
}

inline constexpr int classFamily(int classId) {
    return classId / kClassTiers;
}

inline constexpr bool isStartingClass(int classId) {
    return isValidClass(classId) && classId % kClassTiers == 0;
}

inline constexpr ManaAttribute manaAttribute(int classId) {
    if (!isValidClass(classId) || classId < 3)
        return ManaAttribute::None;
    if (classId >= 18 || classId < 6 || (classId >= 9 && classId < 12))
        return ManaAttribute::Personality;
    if (classId < 15)
        return ManaAttribute::Intellect;
    return ManaAttribute::Both;
}

struct CreationRules {
    std::array<int, kClassFamilyCount> hpBase{};
    std::array<int, kClassFamilyCount> spBase{};
    std::array<int, kClassCount> hpFactor{};
    std::array<int, kClassCount> spFactor{};
    std::array<std::array<int, kAttributeCount>, kClassFamilyCount> startingStats{};
    std::array<std::array<uint8_t, kSkillCount>, kClassFamilyCount> startingSkills{};
};

/**
 * Loads the class arrays: HP and SP base by class family, HP and SP factor by class, and starting stats and skills by
 * class family.
 *
 * @param exe                           `MM6.exe` to read the arrays from.
 */
void loadCreationRules(const Executable &exe);
const CreationRules &creationRules();
bool classLearnsSkill(const Character &character, Skill skill);

}  // namespace mm6
