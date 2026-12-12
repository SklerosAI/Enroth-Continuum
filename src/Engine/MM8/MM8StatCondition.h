#pragma once

#include <stdexcept>
#include <utility>

#include "Engine/MM8/MM8CombatRules.h"
#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {

/** MM8-Rel.exe 0x48FD30..0x48FD76: select one native-order condition, independently of portrait priority. */
template<class HasCondition>
Condition actualStatCondition(const CombatRules &rules, HasCondition &&hasCondition) {
    for (int native : rules.conditionOrder) {
        if (native < 0 || native >= kConditionCount)
            throw std::invalid_argument("MM8 stat condition requires a validated native order");
        const auto condition = static_cast<Condition>(native);
        if (hasCondition(condition))
            return condition;
    }
    return CONDITION_GOOD;
}

template<class HasCondition>
int actualStatConditionPercent(const CombatRules &rules, Attribute stat, HasCondition &&hasCondition) {
    if (stat < ATTRIBUTE_FIRST_STAT || stat > ATTRIBUTE_LAST_STAT)
        throw std::invalid_argument("MM8 stat condition requires a primary attribute");
    const auto condition = actualStatCondition(rules, std::forward<HasCondition>(hasCondition));
    return rules.conditionStatPercent[std::to_underlying(stat)][std::to_underlying(condition)];
}

} // namespace mm8
