#pragma once

namespace mm6 {

enum class SpellbookRead {
    SPELLBOOK_READ_ALREADY_KNOWN,
    SPELLBOOK_READ_CANT_ACT,
    SPELLBOOK_READ_NO_SKILL,
    SPELLBOOK_READ_LEARNED,
};
using enum SpellbookRead;

/**
 * Outcome of a character reading a spellbook. MM6 has no class or mastery gate, any level of the school skill learns
 * every spell of the school.
 *
 * @offset 0x4598DA
 * @param known                         Whether the reader already knows the spell.
 * @param canAct                        Whether the reader can act.
 * @param hasSchoolSkill                Whether the reader has the skill of the spell's school.
 * @return                              The first outcome that applies, in the order MM6 checks them.
 */
inline SpellbookRead readSpellbook(bool known, bool canAct, bool hasSchoolSkill) {
    if (known)
        return SPELLBOOK_READ_ALREADY_KNOWN;
    if (!canAct)
        return SPELLBOOK_READ_CANT_ACT;
    if (!hasSchoolSkill)
        return SPELLBOOK_READ_NO_SKILL;
    return SPELLBOOK_READ_LEARNED;
}

}  // namespace mm6
