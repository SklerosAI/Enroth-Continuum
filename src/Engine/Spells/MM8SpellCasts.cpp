#include "Engine/Spells/MM8SpellCasts.h"

#include "Engine/Spells/CastSpellInfo.h"

namespace mm8 {

CastResult castSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                     SpriteObject &sprite, Pid target, const AIDirection &direction) {
    switch (cast->uSpellID) {
    default:
        return CAST_RESULT_NOT_IMPLEMENTED;
    }
}

} // namespace mm8
