#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Pid.h"

#include "Core/Time/Duration.h"

struct AIDirection;
struct CastSpellInfo;
struct SpriteObject;

namespace mm8 {

/**
 * How a cast of one of MM8's own spells ends, after the exits of MM8's cast queue.
 */
enum class CastResult {
    CAST_RESULT_NOT_IMPLEMENTED, // The caller refuses the cast, nothing is spent.
    CAST_RESULT_SUCCEEDED, // 0x42CC45, the caller sets the recovery and plays the cast reaction and the spell sound.
    CAST_RESULT_FAILED, // 0x42DE28, the caller sets the recovery only.
    CAST_RESULT_REFUSED, // 0x427D06, the cast showed its own refusal and the caller sets no recovery.
};
using enum CastResult;

/**
 * Runs the effect of one of MM8's own spells, engine spells `SPELL_FIRST_MM8` to `SPELL_LAST_MM8`. The caster has the
 * spell points for it, and the cast spends them itself as MM8's cases do.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @param mastery                       Caster's mastery in the spell's skill.
 * @param mana                          Spell points the cast costs.
 * @param[in,out] recoveryTime          Spell recovery, from MM8's spell table.
 * @param sprite                        Spell sprite with MM8's object for the spell set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @return                              How the cast ended.
 */
CastResult castSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                     SpriteObject &sprite, Pid target, const AIDirection &direction);

} // namespace mm8
