#include "Engine/Spells/MM8SpellCasts.h"

#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM8DragonSpells.h"
#include "Engine/Spells/MM8RacialSpells.h"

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
    case SPELL_DARK_ELF_GLAMOUR:
    case SPELL_DARK_ELF_TRAVELERS_BOON:
    case SPELL_DARK_ELF_BLIND:
    case SPELL_DARK_ELF_DARKFIRE_BOLT:
    case SPELL_VAMPIRE_LIFEDRAIN:
    case SPELL_VAMPIRE_LEVITATE:
    case SPELL_VAMPIRE_CHARM:
    case SPELL_VAMPIRE_MISTFORM:
        return castDarkElfVampireSpell(cast, spellLevel, mastery, mana, sprite, target, direction);
    default:
        return CAST_RESULT_NOT_IMPLEMENTED;
    }
}

} // namespace mm8
