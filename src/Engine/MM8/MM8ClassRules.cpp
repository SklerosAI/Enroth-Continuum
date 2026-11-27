#include "MM8ClassRules.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

constexpr std::uint32_t hpBaseAddress = 0x4FF9EC;
constexpr std::uint32_t spBaseAddress = 0x4FF9FC;
constexpr std::uint32_t hpPerLevelAddress = 0x4FFA0C;
constexpr std::uint32_t spPerLevelAddress = 0x4FFA1C;
constexpr std::uint32_t startingStatsAddress = 0x4FFA2C;
constexpr std::uint32_t startingSkillsAddress = 0x4FFBEC;
constexpr std::uint32_t masteryCapsAddress = 0x4FFD24;
constexpr std::uint32_t manaAttributeAddress = 0x48F6AE;

int checkedValue(const Executable &exe, std::uint32_t address, int max) {
    const int value = exe.u8(address);
    if (value > max)
        throw Exception("'{}' holds {} at 0x{:X}, where its class table allows at most {}", exe.displayPath(), value, address, max);
    return value;
}

} // namespace

ClassRules decodeClassRules(const Executable &exe) {
    ClassRules result;
    for (int c = 0; c < kClassCount; c++) {
        result.hpBase[c] = exe.u8(hpBaseAddress + c);
        result.spBase[c] = exe.u8(spBaseAddress + c);
        result.hpPerLevel[c] = exe.u8(hpPerLevelAddress + c);
        result.spPerLevel[c] = exe.u8(spPerLevelAddress + c);
        // The byte table selects Intellect, Personality or the immediate zero-SP return.
        result.manaAttribute[c] = static_cast<ManaAttribute>(checkedValue(exe, manaAttributeAddress + c, 2));
        for (int s = 0; s < kStatCount; s++) {
            const std::uint32_t address = startingStatsAddress + (c * kStatCount + s) * 4;
            result.startingStats[c][s] = {exe.i8(address), exe.i8(address + 1), exe.i8(address + 2), exe.i8(address + 3)};
        }
        for (int k = 0; k < kSkillCount; k++)
            result.masteryCaps[c][k] = checkedValue(exe, masteryCapsAddress + c * kSkillCount + k, 4);
    }
    for (int f = 0; f < kClassFamilyCount; f++)
        for (int k = 0; k < kSkillCount; k++)
            result.startingSkills[f][k] = checkedValue(exe, startingSkillsAddress + f * kSkillCount + k, 2);
    return result;
}

const ClassRules &classRules() {
    static const ClassRules rules = decodeClassRules(executable());
    return rules;
}

} // namespace mm8
