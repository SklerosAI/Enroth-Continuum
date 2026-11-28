#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/MM8SpellCasts.h"
#include "Engine/Pid.h"

struct AIDirection;
struct CastSpellInfo;
struct SpriteObject;

namespace mm8 {

/**
 * Launches Flame Blast's fireball at the target, or along the party's view when there is none.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @param mana                          Spell points the cast costs.
 * @param sprite                        Spell sprite with Flame Blast's object set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @return                              How the cast ended.
 * @offset 0x42750E
 */
CastResult castFlameBlast(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite,
                          Pid target, const AIDirection &direction);

/**
 * Gives the party Fly, as MM8 casts Fly itself. It refuses indoors and for a caster with no spell points to drain.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @param mana                          Spell points the cast costs.
 * @return                              How the cast ended.
 * @offset 0x428D77
 */
CastResult castFlight(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana);

/**
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @return                              Damage that Flame Blast's explosion rolls for one target, before resistance.
 * @offset 0x43970C
 */
int flameBlastDamage(int spellLevel, Mastery mastery);

/**
 * @param spriteIndex                   Index into `pSpriteObjects`.
 * @return                              Whether the sprite is Flame Blast's fireball in flight.
 */
bool isFlameBlastProjectile(int spriteIndex);

/**
 * Explodes Flame Blast's fireball where it hit, as MM8 explodes a Fireball.
 *
 * @param spriteIndex                   Index of the fireball in `pSpriteObjects`.
 * @offset 0x46CB0C
 */
void explodeFlameBlast(int spriteIndex);

} // namespace mm8
