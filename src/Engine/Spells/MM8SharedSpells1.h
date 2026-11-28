#pragma once

#include <optional>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/SpellEnums.h"

class Character;
struct Item;

namespace mm8 {

/**
 * How MM8's cast queue turns down a cast of a shared spell that can't take effect where it was cast. Both show the
 * reason and play the fail sound. MM8 never sets a fraction of the recovery, as `gameplay.spell_failure_recovery_mod`
 * does for MM6 and MM7.
 */
enum class Refusal {
    REFUSAL_NO_RECOVERY, // 0x427D06.
    REFUSAL_FULL_RECOVERY, // 0x42945B, the spell's whole recovery without the cast reaction.
};
using enum Refusal;

/**
 * @param spell                         Engine spell, one of MM8's numbers 1 to 44.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @param mastery                       Caster's mastery in the spell's skill.
 * @param targetHp                      Hit points of the monster hit.
 * @return                              Damage that MM8's spell damage function 0x43962C hard-codes for the spell, or
 *                                      nothing for a spell that rolls its spell table row.
 */
std::optional<int> sharedSpellDamage(SpellId spell, int spellLevel, Mastery mastery, int targetHp);

/**
 * @param character                     Party member with the Weak condition.
 * @return                              Whether the member's weakness doesn't stop Haste. Only MM8 with
 *                                      `gameplay.fix_haste_dead_weak_members` ignores a dead or eradicated member, as
 *                                      the GrayFace patch does.
 */
bool hasteIgnoresWeakness(const Character &character);

} // namespace mm8
