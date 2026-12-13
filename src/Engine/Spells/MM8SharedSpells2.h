#pragma once

#include <optional>
#include <utility>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/MonsterEnums.h"
#include "Engine/Spells/MM8SpellCasts.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/LocalizationEnums.h"
#include "Engine/Pid.h"

#include "Core/Time/Duration.h"

struct AIDirection;
struct CastSpellInfo;
struct SpriteObject;

namespace mm8 {

/**
 * @param id                            Monster id, as MM8's `monsters.txt` numbers it.
 * @return                              Whether MM8 counts the monster as undead. Only vampires, bone dragons and
 *                                      skeleton archers are, MM8's zombies, ghosts and liches aren't.
 * @offset 0x437174
 */
constexpr bool isUndeadMonster(MonsterId id) {
    const int value = std::to_underlying(id);
    return (value >= 49 && value <= 54) || (value >= 163 && value <= 165) || (value >= 172 && value <= 174);
}

/**
 * @param spell                         Engine spell.
 * @return                              Whether MM8 launches the spell from half the party's height rather than a third.
 * @offset 0x426E08, 0x427606, 0x42CC51
 */
constexpr bool launchesFromHalfHeight(SpellId spell) {
    return spell == SPELL_DRAGON_RANGED_ATTACK || spell == SPELL_WATER_ACID_BURST || spell == SPELL_EARTH_BLADES ||
           spell == SPELL_BODY_FLYING_FIST || spell == SPELL_DARK_TOXIC_CLOUD || spell == SPELL_DARK_SHARPMETAL;
}

/**
 * Spends a shared spell's cost at the top of its MM8 case, before any target check, as MM8's cases do with
 * `0x42637D`. The cast prologue has already checked that the caster has the spell points.
 *
 * @param cast                          Queued cast.
 * @param mana                          Spell points the cast costs.
 */
void spendMana(const CastSpellInfo &cast, int mana);

/**
 * Turns a cast down the way MM8's `0x427D06` exit does: the text, the fail sound, and no recovery.
 *
 * @param cast                          Queued cast, cleared.
 * @param text                          Text to show, or none for an MM8 text our MM8 strings don't hold yet.
 * @return                              `CAST_RESULT_REFUSED`.
 */
CastResult refuseCast(CastSpellInfo *cast, std::optional<LstrId> text);

/**
 * @param spell                         Remove Curse, Raise Dead, Resurrection, Cure Paralysis, Cure Insanity, Cure
 *                                      Poison or Cure Disease.
 * @param mastery                       Caster's mastery, below Grandmaster. Grandmaster cures at any age.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @return                              How old a condition MM8's case cures.
 */
Duration cureWindow(SpellId spell, Mastery mastery, int spellLevel);

/**
 * @return                              Power of the Fate buff MM8 casts, added to the next attack roll.
 */
int fatePower(Mastery mastery, int spellLevel);

/**
 * @return                              Power of the Regeneration buff MM8 casts.
 */
int regenerationPower(Mastery mastery);

/**
 * Durations of the buffs MM8's Hour of Power casts.
 */
struct HourOfPowerDurations {
    Duration buffs; // Bless, Heroism, Shield and Stoneskin.
    Duration haste;
};

/**
 * @return                              Durations of the buffs MM8's Hour of Power casts.
 */
HourOfPowerDurations hourOfPowerDurations(Mastery mastery, int spellLevel);

/**
 * The MM8 cases of the shared spells that MM8 casts differently from MM7. Each spends `mana` itself, and the caller
 * finishes the cast by the returned exit.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @param mastery                       Caster's mastery in the spell's skill.
 * @param mana                          Spell points the cast costs.
 * @param[in,out] recoveryTime          Spell recovery, Divine Intervention shortens it.
 * @param sprite                        Spell sprite with MM8's object for the spell set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @return                              How the cast ended.
 */
CastResult castSharedSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                           SpriteObject &sprite, Pid target, const AIDirection &direction);

} // namespace mm8
