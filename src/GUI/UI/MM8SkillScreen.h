#pragma once

#include <array>
#include <span>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"

namespace mm8 { class Executable; }

enum class CharacterSkillGroup { Weapons, Magic, Armor, Misc };

struct MM8SkillScreenRules {
    std::array<std::vector<Skill>, 4> groups;
    int purchaseRankLimit = 0;
};

/** Copies the original visible38 order, excluding the catalog's unused Stealing row, and native rank-purchase cap. */
MM8SkillScreenRules decodeMM8SkillScreenRules(const mm8::Executable &exe);
const MM8SkillScreenRules &mm8SkillScreenRules();

/** MM6/MM7 retain their existing group lists. MM8 uses its selected executable's native catalog bindings. */
std::span<const Skill> characterSkillGroup(GameTitle title, CharacterSkillGroup group);

/** Zero for skills without an MM8 screen row. Stored ranks above this purchase cap remain losslessly representable. */
int mm8SkillPurchaseLimit(Skill skill);

/** Validates the complete unsigned message before narrowing to Skill, and requires a current MM8 skills button. */
bool isCurrentMM8SkillScreenRow(unsigned int messageParameter);
