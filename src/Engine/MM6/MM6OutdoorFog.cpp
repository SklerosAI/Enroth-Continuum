#include "MM6OutdoorFog.h"

#include <cassert>
#include <cstring>

#include "Engine/MM6/MM6Executable.h"

#include "Library/Random/RandomEngine.h"

namespace mm6 {

static constexpr size_t VISIT_BLOCK_SIZE = 56;
static constexpr size_t FOG_OFFSET = 20; // Weather flags, then the two fog distances.

FogChances decodeFogChances(const Executable &exe) {
    FogChances result;
    for (size_t row = 0; row < result.size(); row++)
        for (size_t kind = 0; kind < 3; kind++)
            result[row][kind] = exe.u8(0x4C1F18 + 3 * row + kind);
    return result;
}

const FogChances &fogChances() {
    static const FogChances chances = decodeFogChances(executable());
    return chances;
}

static int fogRow(std::string_view mapFileName) {
    int column = 4;
    if (mapFileName.size() > 3) {
        const char letter = mapFileName[3] | 0x20;
        if (letter >= 'a' && letter <= 'e')
            column = letter - 'a';
    }
    int row = 2;
    if (mapFileName.size() > 4 && mapFileName[4] >= '1' && mapFileName[4] <= '2')
        row = mapFileName[4] - '1';
    return column + 5 * row;
}

OutdoorFog rollOutdoorFog(const FogChances &chances, std::string_view mapFileName, const OutdoorFog &previous, RandomEngine *rng) {
    const std::array<std::uint8_t, 3> &row = chances[fogRow(mapFileName)];
    const int roll = rng->random(100);
    if (roll < row[0])
        return {true, 4096, 8192};
    if (roll < row[0] + row[1])
        return {true, 0, 4096};
    if (row[2] && roll < row[0] + row[1] + row[2])
        return {true, 0, 2048};
    return {false, previous.weakDistance, previous.strongDistance};
}

static std::int32_t readInt(std::span<const std::uint8_t> bytes, size_t offset) {
    std::int32_t result = 0;
    std::memcpy(&result, bytes.data() + offset, sizeof(result));
    return result;
}

static void writeInt(std::span<std::uint8_t> bytes, size_t offset, std::int32_t value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

OutdoorFog mapVisitFog(std::span<const std::uint8_t> deltaBytes) {
    assert(deltaBytes.size() >= VISIT_BLOCK_SIZE);
    const std::span<const std::uint8_t> visit = deltaBytes.last(VISIT_BLOCK_SIZE);
    return {(readInt(visit, FOG_OFFSET) & 1) != 0, readInt(visit, FOG_OFFSET + 4), readInt(visit, FOG_OFFSET + 8)};
}

void recordMapVisitFog(std::span<std::uint8_t> deltaBytes, const OutdoorFog &fog) {
    assert(deltaBytes.size() >= VISIT_BLOCK_SIZE);
    const std::span<std::uint8_t> visit = deltaBytes.last(VISIT_BLOCK_SIZE);
    writeInt(visit, FOG_OFFSET, (readInt(visit, FOG_OFFSET) & ~1) | (fog.foggy ? 1 : 0));
    writeInt(visit, FOG_OFFSET + 4, fog.weakDistance);
    writeInt(visit, FOG_OFFSET + 8, fog.strongDistance);
}

} // namespace mm6
