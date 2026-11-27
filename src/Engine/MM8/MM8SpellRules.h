#pragma once

#include <array>

namespace mm8 {

class Executable;

inline constexpr int kSpellRowCount = 133;

/**
 * One row of MM8's spell table in `MM8-Rel.exe`. Index 0 is unused, the rest are MM8's own spell numbers, see
 * `mm8::engineSpell`. Mastery-indexed arrays go novice, expert, master, grandmaster.
 */
struct SpellRule {
    std::array<int, 4> mana = {};
    std::array<int, 4> recovery = {}; // In game ticks, as MM7's SpellData uses them.
    int damageAdd = 0;
    int damageDiceSides = 0;
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The spell table, indexed by MM8's spell numbers.
 * @throws Exception                    When a row has a negative cost or recovery.
 */
std::array<SpellRule, kSpellRowCount> decodeSpellRules(const Executable &exe);

} // namespace mm8
