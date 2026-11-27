#pragma once

#include <array>

#include "Utility/Segment.h"

namespace mm8 {
class Executable;

using ChestTreasureRanges = std::array<std::array<Segment<int>, 7>, 7>;
ChestTreasureRanges decodeChestTreasureRanges(const Executable &exe);
Segment<int> chestTreasureRange(int marker, int mapLevel);
} // namespace mm8
