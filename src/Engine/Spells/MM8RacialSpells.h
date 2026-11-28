#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/MM8SpellCasts.h"
#include "Engine/Pid.h"

#include "Core/Time/Duration.h"

class Character;
struct MonsterInfo;

namespace mm8 {

/**
 * Runs a Dark Elf or Vampire projectile ability: Blind, Darkfire Bolt, Lifedrain or Charm. See `castSpell` for the
 * parameters and the result.
 *
 * @offset 0x42750E
 */
CastResult castDarkElfVampireSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana,
                                   SpriteObject &sprite, Pid target, const AIDirection &direction);

/**
 * @param seconds                       Game seconds of a spell effect.
 * @return                              Duration MM8 gives it. MM8 scales by the float 1/30, which makes a 336-day effect
 *                                      6 ticks longer than the exact conversion.
 */
Duration spellDuration(int64_t seconds);

/**
 * @offset 0x46CA10
 *
 * @param spriteIndex                   Blind projectile, an index into `pSpriteObjects`.
 * @param pid                           What it hit.
 * @return                              Result for `processSpellImpact`.
 */
bool blindImpact(int spriteIndex, Pid pid);

/**
 * @offset 0x46CDDE
 *
 * @param spriteIndex                   Darkfire Bolt or Lifedrain projectile, an index into `pSpriteObjects`.
 * @param pid                           What it hit.
 * @return                              Result for `processSpellImpact`.
 */
bool damageBoltImpact(int spriteIndex, Pid pid);

/**
 * @offset 0x46CC0F
 *
 * @param spriteIndex                   Vampire Charm projectile, an index into `pSpriteObjects`.
 * @param pid                           What it hit.
 * @return                              Result for `processSpellImpact`.
 */
bool charmImpact(int spriteIndex, Pid pid);

/**
 * @offset 0x437C0D
 *
 * @param monster                       Monster that Darkfire Bolt hits.
 * @return                              Fire when the monster's fire resistance is the lower one, dark otherwise.
 */
DamageType darkfireDamageType(const MonsterInfo &monster);

/**
 * @offset 0x43974F
 *
 * @param spellLevel                    Caster's Vampire Ability level.
 * @param mastery                       Caster's Vampire Ability mastery.
 * @return                              Lifedrain damage roll.
 */
int lifedrainDamage(int spellLevel, Mastery mastery);

/**
 * Heals the caster of a Lifedrain that hits.
 *
 * @offset 0x437FC0
 *
 * @param caster                        Character who cast Lifedrain.
 * @param monsterHp                     Monster's hit points before the hit.
 * @param damage                        Damage the hit deals, after resistances.
 */
void lifedrainHeal(Character &caster, int monsterHp, int damage);

} // namespace mm8
