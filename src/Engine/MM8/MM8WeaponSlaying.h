#pragma once

#include <array>
#include <utility>
#include <vector>

namespace mm8 {

class Executable;

/** One original slaying branch, in native precedence order. Zero means no artifact exception. */
struct WeaponSlayingRule {
    int enchantment = 0;
    int mainHandArtifact = 0;
    int otherArtifact = 0;
    std::vector<std::pair<int, int>> monsterRanges;
};

struct WeaponSlayingRules {
    std::array<WeaponSlayingRule, 4> branches;
};

WeaponSlayingRules decodeWeaponSlayingRules(const Executable &exe);
const WeaponSlayingRules &weaponSlayingRules();

/** Native branch precedence applies even when an artifact carries a different slaying enchantment. */
bool weaponSlays(const WeaponSlayingRules &rules, int item, int enchantment, int monster, bool mainHand);

} // namespace mm8
