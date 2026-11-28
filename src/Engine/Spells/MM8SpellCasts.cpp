#include "Engine/Spells/MM8SpellCasts.h"

#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM8RacialSpells.h"

namespace mm8 {

CastResult castSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                     SpriteObject &sprite, Pid target, const AIDirection &direction) {
    switch (cast->uSpellID) {
    case SPELL_DARK_ELF_BLIND:
    case SPELL_DARK_ELF_DARKFIRE_BOLT:
    case SPELL_VAMPIRE_LIFEDRAIN:
    case SPELL_VAMPIRE_CHARM:
        return castDarkElfVampireSpell(cast, spellLevel, mastery, mana, sprite, target, direction);
    default:
        return CAST_RESULT_NOT_IMPLEMENTED;
    }
}

} // namespace mm8
