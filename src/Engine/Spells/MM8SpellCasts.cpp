#include "Engine/Spells/MM8SpellCasts.h"

#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM8DragonSpells.h"

namespace mm8 {

CastResult castSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                     SpriteObject &sprite, Pid target, const AIDirection &direction) {
    switch (cast->uSpellID) {
    case SPELL_LIGHT_SUMMON_WISP:
        return castSummonWisp(cast, spellLevel, mastery, mana);
    case SPELL_DRAGON_FLAME_BLAST:
        return castFlameBlast(cast, spellLevel, mastery, mana, sprite, target, direction);
    case SPELL_DARK_DARK_GRASP:
        return castDarkGrasp(cast, spellLevel, mastery, mana, sprite, target, direction);
    case SPELL_DRAGON_FEAR:
        return castFear(cast, spellLevel, mastery, mana, sprite, target, direction);
    case SPELL_DRAGON_FLIGHT:
        return castFlight(cast, spellLevel, mastery, mana);
    case SPELL_DRAGON_WING_BUFFET:
        return castWingBuffet(cast, mana);
    default:
        return CAST_RESULT_NOT_IMPLEMENTED;
    }
}

} // namespace mm8
