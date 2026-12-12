#pragma once

#include <cstdint>
#include <stdexcept>
#include <utility>

#include "Engine/MM8/MM8CombatRules.h"
#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {

/** Owned MM8 0x48FD79: the first threshold strictly above the actual age selects the percentage. */
inline int ageStatPercent(const CombatRules &rules, Attribute stat, int actualAge) {
    if (stat < ATTRIBUTE_FIRST_STAT || stat > ATTRIBUTE_LAST_STAT)
        throw std::invalid_argument("MM8 age scaling requires a primary attribute");
    for (int bracket = 0; bracket < kAgeBracketCount; ++bracket)
        if (actualAge < rules.ageThresholds[bracket])
            return rules.ageStatPercent[std::to_underlying(stat)][bracket];
    return 100;
}

/** Owned MM8 0x48DFD4..0x48DFFA: signed age division, then condition division, before additive bonuses. */
inline int statAfterAgeAndCondition(const CombatRules &rules, Attribute stat, int actualAge, int nativeBase, int conditionPercent) {
    if (nativeBase < INT16_MIN || nativeBase > INT16_MAX || conditionPercent < 0 || conditionPercent > UINT8_MAX)
        throw std::invalid_argument("MM8 stat scaling requires native stored operands");
    const int aged = nativeBase * ageStatPercent(rules, stat, actualAge) / 100;
    return aged * conditionPercent / 100;
}

} // namespace mm8
