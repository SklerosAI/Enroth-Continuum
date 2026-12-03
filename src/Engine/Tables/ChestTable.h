#pragma once

#include <array>

#include "Engine/Data/ChestData.h"
#include "Engine/GameTitle.h"

extern std::array<ChestData, 8> chestTable;

void initializeChests(GameTitle title = GameTitle::MM7);
