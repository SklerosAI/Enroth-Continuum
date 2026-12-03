#pragma once

#include <array>
#include <string>
#include <string_view>

namespace mm8 {

class Executable;

inline constexpr int kSpecialTransitionCount = 14;

struct TransitionRules {
    std::array<std::string, kSpecialTransitionCount> specialMaps;
    int stillAnimation = 0;
};

/** Original special-map names and the house-animation marker that selects a still transition image. */
TransitionRules decodeTransitionRules(const Executable &exe);
const TransitionRules &transitionRules();

/** One-based trans.txt row, or zero for an ordinary destination. Retains the native placeholder's row. */
int specialTransitionString(const TransitionRules &rules, std::string_view map);

} // namespace mm8
