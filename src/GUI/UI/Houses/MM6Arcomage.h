#pragma once

#include <string>

#include "Engine/Data/HouseEnums.h"
#include "Library/Geometry/Point.h"

namespace mm6 {

void recordArcomageGameResult(HouseId house, bool playerWon);
std::string arcomageChampionshipText();
bool openArcomageRewardChest(HouseId house);
bool isArcomageRewardChest(int chestId);
bool closeArcomageRewardChest();
void takeArcomageReward(bool grab, Pointi position = {});

} // namespace mm6
