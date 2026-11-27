#pragma once

#include <array>

#include "Engine/MM8/MM8ClassRules.h"

namespace mm8 {

class Executable;

inline constexpr int kWeaponRecoveryCount = 13;
inline constexpr int kConditionCount = 18;
inline constexpr int kAgeBracketCount = 4;
inline constexpr int kStatBonusStepCount = 29;

/**
 * One step of the stat bonus table. A stat gets the bonus of the first step whose threshold it reaches.
 */
struct StatBonusStep {
    int threshold = 0;
    int bonus = 0;
};

/**
 * MM8 recovery, condition, ageing and stat bonus rules from `MM8-Rel.exe`. Skills and conditions are MM8's own
 * numbers. Stats are ordered as in `ClassRules`. Percentages scale a stat.
 */
struct CombatRules {
    std::array<int, kWeaponRecoveryCount> weaponRecovery = {}; // By skill, staff to plate. No item's skill selects the last slot.
    std::array<int, kConditionCount> conditionOrder = {}; // Most important first. The first one a character has scales its stats.
    std::array<std::array<int, kConditionCount + 1>, kStatCount> conditionStatPercent = {}; // The last column is for no condition.
    std::array<int, kAgeBracketCount> ageThresholds = {};
    std::array<std::array<int, kAgeBracketCount>, kStatCount> ageStatPercent = {}; // An age takes the first bracket whose threshold is above it, 100 past the last.
    std::array<StatBonusStep, kStatBonusStepCount> statBonusSteps = {};
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The rules it holds.
 * @throws Exception                    When a recovery is negative, a condition is out of range, or the last stat
 *                                      bonus step doesn't end the table.
 */
CombatRules decodeCombatRules(const Executable &exe);

} // namespace mm8
