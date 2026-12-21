#pragma once

#include <array>

namespace mm8 {

class Executable;

inline constexpr int kSpellRowCount = 133;
inline constexpr int kSpellObjectRowCount = 138;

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
 * @param fixPsychicShock               Opt-in K2 projection for the complete recognized original numeric bank only.
 *                                      Pure/default decoding remains native. Unknown/modified banks keep every field.
 * @return                              The selected spell table, indexed by MM8's spell numbers.
 * @throws Exception                    When a row has a negative cost or recovery.
 */
std::array<SpellRule, kSpellRowCount> decodeSpellRules(const Executable &exe, bool fixPsychicShock = false);

/**
 * Sounds and sprite objects of MM8's spells in `MM8-Rel.exe`, indexed by MM8's spell numbers. Index 0 is unused.
 * Object rows 133 to 137 are projectiles MM8 launches through its spell queue without being spells, such as the bow's
 * arrow and the Dragon classes' ranged attack. They have no sound row.
 */
struct SpellPresentation {
    std::array<int, kSpellRowCount> sounds = {};
    std::array<int, kSpellObjectRowCount> objects = {}; // Object ids, as MM7's `SpellSpriteMapping` holds them.
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The spell sound and sprite object tables.
 * @throws Exception                    When a sound or object id is negative.
 */
SpellPresentation decodeSpellPresentation(const Executable &exe);

} // namespace mm8
