#pragma once

#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/ItemEnums.h"

class Character;
struct ItemTable;

namespace arcomage {

inline constexpr std::string_view magisterIdentity = "enroth.arcomage.magister";
inline constexpr std::string_view warlordIdentity = "enroth.arcomage.warlord";
inline constexpr std::string_view magisterIcon = "images/arcomage-magister.png";
inline constexpr std::string_view warlordIcon = "images/arcomage-warlord.png";

inline constexpr std::string_view architectIdentity = "enroth.arcomage.architect";
inline constexpr std::string_view architectIcon = "images/arcomage-architect.png";

bool isMagisterRing(GameTitle title, ItemId item);
bool isWarlordRing(GameTitle title, ItemId item);
bool isChampionshipRing(GameTitle title, ItemId item);
bool isArchitectRing(GameTitle title, ItemId item);
bool wearsArchitectRing(const Character &character);
bool isUtilitySkill(Skill skill);
/** Creates compatible identities in reserved slots; does not implement character transfers. */
void initializeArtifacts(ItemTable *table);
/** Temporary equipment projection. Trained skills and normal class caps are never changed. */
CombinedSkillValue applySkillEffects(const Character &character, Skill skill, CombinedSkillValue natural);
/** Adds the ring to the original championship chest after Gina's hand-in, without replacing any contents. */
void prepareArchitectReward(int chestId);

} // namespace arcomage
