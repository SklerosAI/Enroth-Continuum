#pragma once

#include <string_view>

#include "Engine/MM8/MM8CustomRecruits.h"

namespace mm8 {

inline constexpr std::string_view valkyrieDefinitionId = "enroth:valkyrie";
inline constexpr std::string_view valkyrieInstanceId = "enroth:valkyrie-ravenshore";
inline constexpr std::string_view valkyrieAppearanceId = "enroth:valkyrie"; // Registered on native face 3 by an appearance pack.

/** The Dragoon option's Inn recruit. Ravenshore's Adventurer's Inn offers her for free from the start of a campaign. */
CustomRecruitBuiltins valkyrieRecruit();

} // namespace mm8
