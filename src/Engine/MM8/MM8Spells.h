#pragma once

#include <optional>
#include <utility>

#include "Engine/Spells/SpellEnums.h"

namespace mm8 {

/**
 * @param nativeSpell                   Spell number as MM8 data stores it, from 1 to 132.
 * @return                              The engine spell, or `std::nullopt` for the racial slots MM8 leaves unused.
 */
inline std::optional<SpellId> engineSpell(int nativeSpell) {
    // MM8 keeps MM7's numbers for 1 to 99, except that it reorders three Mind spells and puts its own spells in the
    // slots of Summon Elemental and Sacrifice. The Dark Elf, Vampire and Dragon schools take 11 slots each from 100,
    // and use the first four.
    switch (nativeSpell) {
    case 56: return SPELL_MIND_TELEPATHY;
    case 57: return SPELL_MIND_REMOVE_FEAR;
    case 59: return SPELL_MIND_MIND_BLAST;
    case 82: return SPELL_LIGHT_SUMMON_WISP;
    case 96: return SPELL_DARK_DARK_GRASP;
    default: break;
    }
    if (nativeSpell >= 1 && nativeSpell <= 99)
        return static_cast<SpellId>(nativeSpell);
    for (int school = 0; school < 3; school++) {
        const int index = nativeSpell - 100 - 11 * school;
        if (index >= 0 && index < 4)
            return static_cast<SpellId>(std::to_underlying(SPELL_DARK_ELF_GLAMOUR) + 4 * school + index);
    }
    return std::nullopt;
}

/**
 * @param spell                         Engine spell.
 * @return                              MM8's number for the spell, or `std::nullopt` for a spell MM8 doesn't have.
 */
inline std::optional<int> nativeSpellNumber(SpellId spell) {
    for (int native = 1; native <= 132; native++)
        if (engineSpell(native) == spell)
            return native;
    return std::nullopt;
}

} // namespace mm8
