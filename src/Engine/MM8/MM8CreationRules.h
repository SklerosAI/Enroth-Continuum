#pragma once

#include <array>

#include "Engine/MM8/MM8ClassRules.h"

#include "Utility/Exception.h"

namespace mm8 {

inline constexpr int kCreationPointBudget = 15; // MM8-Rel.exe 0x49170C, protagonist only.

inline void requireCreationStat(const StartingStat &rule) {
    if (rule.cost <= 0 || rule.gain <= 0)
        throw Exception("Invalid MM8 creation stat exchange rate");
}

/** Native creation points use the class's stat exchange rates, not MM7's race table. */
inline int creationPointsRemaining(const std::array<StartingStat, kStatCount> &rules,
                                   const std::array<int, kStatCount> &stats) {
    int remaining = kCreationPointBudget;
    for (int i = 0; i < kStatCount; ++i) {
        const StartingStat &rule = rules[i];
        requireCreationStat(rule);
        if (stats[i] < rule.base)
            remaining += (rule.base - stats[i]) * rule.gain / rule.cost;
        else
            remaining += (rule.base - stats[i]) * rule.cost / rule.gain;
    }
    return remaining;
}

/** Native minus button, including its two-point floor below the class's base stat. */
inline int decreasedCreationStat(const StartingStat &rule, int current) {
    requireCreationStat(rule);
    const int step = current <= rule.base ? rule.cost : rule.gain;
    return current - step >= rule.base - 2 ? current - step : current;
}

/** Native plus button, requiring the full point cost and respecting the class's maximum. */
inline int increasedCreationStat(const StartingStat &rule, int current, int remaining) {
    requireCreationStat(rule);
    const int cost = current < rule.base ? rule.gain : rule.cost;
    const int gain = current < rule.base ? rule.cost : rule.gain;
    return remaining >= cost && current + gain <= rule.max ? current + gain : current;
}

} // namespace mm8
