#pragma once

#include <array>
#include <string>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"

namespace minotaur {

constexpr bool isMM7Class(Class cls) {
    return cls >= CLASS_MINOTAUR_CLERIC && cls <= CLASS_MINOTAUR_DARK_LORD;
}

constexpr bool isMM6Class(Class cls) {
    return static_cast<int>(cls) >= 18 && static_cast<int>(cls) <= 20;
}

constexpr bool isMM7Face(int face) {
    return face == 25 || face == 26;
}

bool enabled(GameTitle title);
bool ready(GameTitle title);
Class clericClass(GameTitle title, Class cls);
Class promotionClass(GameTitle title, Class current, Class cleric);
const std::string &className(Class cls);
const std::string &classDescription(Class cls);

struct CreationAttribute {
    int base;
    int maximum;
    int cost;
    int gain;
};

/** Decoded from the owner's GOG 1.0 MM8-Rel.exe. No native table data is embedded in the mod. */
struct MartialRules {
    std::array<int, 2> hpBase{};
    std::array<int, 2> hpGrowth{};
    std::array<CreationAttribute, 7> attributes{};
    std::array<std::array<Mastery, 39>, 2> caps{};
};

const CreationAttribute &creationAttribute(Attribute stat);
const MartialRules &martialRules();
Mastery masteryCap(Class cls, Skill skill);
SkillAffinity startingAffinity(Class cls, Skill skill);
int healthBase(Class cls);
int healthGrowth(Class cls);

} // namespace minotaur
