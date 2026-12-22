#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

namespace mm8 {
/**
 * Exact original scripts only. Selected D7/D8, D2, D11, D12, D4, D3, D6, D9/D10, D13, D14 and D15 transforms and the
 * Silver Dust cargo, cargo refusal, Abandoned Temple prophecy, Ancient Troll Home clearing and Wyvern Horn price repairs
 * coalesce before publication.
 */
std::optional<std::string> patchedQuestDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                              bool heartDepartureRewards, bool guardReload, bool dragonTopic,
                                              bool cauriRescue = false, bool dysonRecruitment = false, bool trashPerception = false,
                                              bool entranceFacing = false, bool secretPerception = false,
                                              bool blackmailWererats = false, bool guardCalm = false,
                                              bool ravenshoreEvents = false, bool silverDustCargo = false,
                                              bool cargoRefusal = false, bool templeProphecies = false,
                                              bool trollHomeClearing = false, bool wyvernHornPrice = false);
} // namespace mm8
