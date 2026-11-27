#include "MM8CombatRules.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr std::uint32_t weaponRecoveryAddress = 0x4FFF94;
static constexpr std::uint32_t conditionOrderAddress = 0x4FFFB0;
static constexpr std::uint32_t conditionStatPercentAddress = 0x500000;
static constexpr std::uint32_t ageThresholdsAddress = 0x500088;
static constexpr std::uint32_t ageStatPercentAddress = 0x500098;
static constexpr std::uint32_t statBonusThresholdsAddress = 0x5000B4;
static constexpr std::uint32_t statBonusesAddress = 0x5000F0;

CombatRules decodeCombatRules(const Executable &exe) {
    CombatRules result;
    for (int skill = 0; skill < kWeaponRecoveryCount; skill++) {
        const std::uint32_t address = weaponRecoveryAddress + 2 * skill;
        result.weaponRecovery[skill] = exe.i16(address);
        if (result.weaponRecovery[skill] < 0)
            throw Exception("'{}' holds a negative weapon recovery at 0x{:X}", exe.displayPath(), address);
    }

    for (int i = 0; i < kConditionCount; i++) {
        const std::uint32_t address = conditionOrderAddress + 4 * i;
        result.conditionOrder[i] = exe.i32(address);
        if (result.conditionOrder[i] < 0 || result.conditionOrder[i] >= kConditionCount)
            throw Exception("'{}' holds condition {} at 0x{:X}, out of range", exe.displayPath(), result.conditionOrder[i], address);
    }

    for (int stat = 0; stat < kStatCount; stat++) {
        for (int condition = 0; condition <= kConditionCount; condition++)
            result.conditionStatPercent[stat][condition] = exe.u8(conditionStatPercentAddress + stat * (kConditionCount + 1) + condition);
        for (int bracket = 0; bracket < kAgeBracketCount; bracket++)
            result.ageStatPercent[stat][bracket] = exe.u8(ageStatPercentAddress + stat * kAgeBracketCount + bracket);
    }

    for (int bracket = 0; bracket < kAgeBracketCount; bracket++)
        result.ageThresholds[bracket] = exe.i32(ageThresholdsAddress + 4 * bracket);

    for (int step = 0; step < kStatBonusStepCount; step++)
        result.statBonusSteps[step] = {exe.i16(statBonusThresholdsAddress + 2 * step), exe.i8(statBonusesAddress + step)};
    if (result.statBonusSteps.back().threshold != 0)
        throw Exception("'{}' has no zero threshold ending its stat bonus table at 0x{:X}", exe.displayPath(), statBonusThresholdsAddress);

    return result;
}

} // namespace mm8
