#pragma once

#include <array>
#include <bitset>
#include <climits>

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
                                   const std::array<int, kStatCount> &stats, int budget = kCreationPointBudget) {
    int remaining = budget;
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

/** Exact finite reachability under the existing plus/minus controls, including the two-point below-base floor. */
inline bool hasCreationPointAllocation(const std::array<StartingStat, kStatCount> &rules) {
    constexpr int refundBound = 2 * INT8_MAX * kStatCount;
    std::bitset<2 * refundBound + kCreationPointBudget + 1> possible;
    possible.set(refundBound);
    for (const auto &rule : rules) {
        requireCreationStat(rule);
        if (rule.base < 0 || rule.max < rule.base || rule.max > INT8_MAX || rule.cost > INT8_MAX || rule.gain > INT8_MAX)
            throw Exception("MM8 creation allocation requires bounded native stat rules");
        decltype(possible) next;
        for (int increments = 0; rule.base + increments * rule.gain <= rule.max; ++increments) {
            const int cost = increments * rule.cost;
            if (cost > refundBound + kCreationPointBudget)
                break; // Even all remaining below-base refunds cannot bring this choice back to the target.
            next |= possible << cost;
        }
        for (int decrements = 1; decrements * rule.cost <= 2; ++decrements)
            next |= possible >> (decrements * rule.gain);
        possible = next;
    }
    return possible.test(refundBound + kCreationPointBudget);
}

} // namespace mm8
