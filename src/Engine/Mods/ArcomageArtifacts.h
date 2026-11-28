#pragma once

#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

class Character;
struct ItemTable;

namespace arcomage {

inline constexpr std::string_view architectIdentity = "enroth.arcomage.architect";
inline constexpr std::string_view architectIcon = "images/arcomage-architect.png";

bool isArchitectRing(GameTitle title, ItemId item);
bool wearsArchitectRing(const Character &character);
bool isUtilitySkill(Skill skill);
void initializeArchitectRing(ItemTable *table);
/** Adds the ring to the original championship chest after Gina's hand-in, without replacing any contents. */
void prepareArchitectReward(int chestId);

} // namespace arcomage
