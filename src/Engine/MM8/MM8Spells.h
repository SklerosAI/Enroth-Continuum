#pragma once

#include <array>
#include <optional>
#include <stdexcept>
#include <utility>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm8 {

/**
 * @param nativeSpell                   Spell number as MM8 data stores it, from 1 to 132.
 * @return                              The engine spell, or `std::nullopt` for the racial slots MM8 leaves unused.
 */
inline std::optional<SpellId> engineSpell(int nativeSpell) {
    if (nativeSpell < 1 || nativeSpell > 132)
        return std::nullopt;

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
    if (nativeSpell <= 99)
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

/**
 * @param wand                          MM8 wand, items 152 to 176.
 * @return                              The engine spell the wand casts.
 */
inline SpellId spellForWand(ItemId wand) {
    static constexpr int kFirstWand = 152;
    static constexpr std::array<int, 25> kNativeSpells = { // MM8-Rel.exe 0x4F72C4, indexed by item number less 152.
        2, 15, 24, 34, 70, 78, 26, 52, 59, 37, 6, 29, 18, 39, 62, 32, 76, 41, 81, 90, 20, 44, 93, 92, 11
    };
    const int index = std::to_underlying(wand) - kFirstWand;
    if (index < 0 || index >= std::ssize(kNativeSpells))
        throw std::out_of_range("Not an MM8 wand");
    return engineSpell(kNativeSpells[index]).value();
}

/**
 * @param scroll                        MM8 spell scroll, items 300 to 398.
 * @return                              The engine spell the scroll casts.
 */
inline SpellId spellForScroll(ItemId scroll) {
    const int item = std::to_underlying(scroll);
    if (item < 300 || item > 398)
        throw std::out_of_range("Not an MM8 spell scroll");
    return engineSpell(item - 299).value(); // MM8-Rel.exe 0x468047 reads the native spell as the item number less 299.
}

/**
 * @param book                          MM8 spellbook, items 400 to 498.
 * @return                              Native spell number the book teaches.
 */
inline int nativeSpellbookSpell(ItemId book) {
    const int item = std::to_underlying(book);
    if (item < 400 || item > 498)
        throw std::out_of_range("Not an MM8 spellbook");
    return item - 399; // MM8-Rel.exe 0x467F24 takes the item number less 400 as the zero-based spell.
}

/**
 * @param book                          MM8 spellbook, items 400 to 498.
 * @return                              The engine spell the book teaches.
 */
inline SpellId spellForSpellbook(ItemId book) {
    return engineSpell(nativeSpellbookSpell(book)).value();
}

/**
 * @param book                          MM8 spellbook, items 400 to 498.
 * @return                              Mastery the reader needs in the book's school. MM8-Rel.exe 0x467F8C takes it
 *                                      from the spell's place in its school: the first four at Novice, then three at
 *                                      Expert, three at Master and the last at Grandmaster.
 */
inline Mastery spellbookMastery(ItemId book) {
    const int place = (nativeSpellbookSpell(book) - 1) % 11 + 1;
    if (place <= 4)
        return MASTERY_NOVICE;
    if (place <= 7)
        return MASTERY_EXPERT;
    if (place <= 10)
        return MASTERY_MASTER;
    return MASTERY_GRANDMASTER;
}

} // namespace mm8
