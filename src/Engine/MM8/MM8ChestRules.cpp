#include "MM8ChestRules.h"

#include "Engine/MM8/MM8Executable.h"
#include "Utility/Exception.h"

namespace mm8 {
ChestTreasureRanges decodeChestTreasureRanges(const Executable &exe) {
    ChestTreasureRanges result;
    // GOG 1.0 GenerateChests at 0x44EC9D indexes abs(marker) * 7 + map treasure level.
    for (int marker = 1; marker <= 7; ++marker) {
        for (int map = 0; map <= 6; ++map) {
            const int address = 0x4F9C7E + (marker * 7 + map) * 2;
            const int low = exe.u8(address);
            const int high = exe.u8(address + 1);
            if (low < 1 || high > 7 || low > high)
                throw Exception("Invalid MM8 chest treasure range for marker {} and map level {}", marker, map);
            result[marker - 1][map] = {low, high};
        }
    }
    return result;
}

Segment<int> chestTreasureRange(int marker, int mapLevel) {
    if (marker < -7 || marker > -1 || mapLevel < 0 || mapLevel > 6)
        throw Exception("Invalid MM8 chest treasure marker {} or map level {}", marker, mapLevel);
    static const auto ranges = decodeChestTreasureRanges(executable());
    return ranges.at(-marker - 1).at(mapLevel);
}
} // namespace mm8
