#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

namespace mm8 {
/** Exact original scripts only; selected D7/D8, D11, D4, D3, D6 and D13 transforms coalesce before publication. */
std::optional<std::string> patchedQuestDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                              bool heartDepartureRewards, bool guardReload, bool dragonTopic,
                                              bool cauriRescue = false, bool dysonRecruitment = false, bool trashPerception = false);
} // namespace mm8
