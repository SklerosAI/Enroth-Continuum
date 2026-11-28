#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/MM8SpellCasts.h"
#include "Engine/Pid.h"

class Character;
struct AIDirection;
struct CastSpellInfo;
struct SpriteObject;

namespace mm8 {

/**
 * Summons a wisp next to the party that fights for it until the spell runs out. Each caster has a limit of wisps.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's Light Magic level.
 * @param mastery                       Caster's Light Magic mastery.
 * @param mana                          Spell points the cast costs.
 * @return                              How the cast ended.
 * @offset 0x42C12B
 */
CastResult castSummonWisp(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana);

/**
 * Launches Dark Grasp's projectile at the target, or along the party's view when there is none.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's Dark Magic level.
 * @param mastery                       Caster's Dark Magic mastery.
 * @param mana                          Spell points the cast costs.
 * @param sprite                        Spell sprite with Dark Grasp's object set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @return                              How the cast ended.
 * @offset 0x42750E
 */
CastResult castDarkGrasp(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite,
                         Pid target, const AIDirection &direction);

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
 * Frightens monsters. Below Master it launches a projectile at the target, at Master it frightens every monster within
 * 512 of the party, at Grandmaster every monster in view. The mass casts stop at the first undead monster in the list.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @param mana                          Spell points the cast costs.
 * @param sprite                        Spell sprite with Fear's object set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @return                              How the cast ended.
 * @offset 0x42D7FB
 */
CastResult castFear(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                    const AIDirection &direction);

/**
 * Stuns the monsters in view within 2048 and blows them and the projectiles in view away from the party. Malevolent
 * boulders and monsters in the middle of an attack are left alone.
 *
 * @param cast                          Queued cast.
 * @param mana                          Spell points the cast costs.
 * @return                              How the cast ended.
 * @offset 0x42DB59
 */
CastResult castWingBuffet(CastSpellInfo *cast, int mana);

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

/**
 * @param spriteIndex                   Index into `pSpriteObjects`.
 * @return                              Whether the sprite is Fear's projectile in flight.
 */
bool isFearProjectile(int spriteIndex);

/**
 * Frightens the monster that Fear's projectile hit, unless it resists through its Mind resistance, and removes the
 * projectile.
 *
 * @param spriteIndex                   Index of the projectile in `pSpriteObjects`.
 * @param target                        What the projectile hit.
 * @offset 0x46CB60
 */
void fearImpact(int spriteIndex, Pid target);

/**
 * @param spriteIndex                   Index into `pSpriteObjects`.
 * @return                              Whether the sprite is Dark Grasp's projectile in flight.
 */
bool isDarkGraspProjectile(int spriteIndex);

/**
 * Unless the monster that Dark Grasp's projectile hit resists through its Dark resistance, quarters its speed, halves
 * its armor and its melee damage and keeps it from shooting and casting. Removes the projectile.
 *
 * @param spriteIndex                   Index of the projectile in `pSpriteObjects`.
 * @param target                        What the projectile hit.
 * @offset 0x46C63D
 */
void darkGraspImpact(int spriteIndex, Pid target);

/**
 * @param character                     Party member about to attack.
 * @return                              Whether the character attacks with MM8's Dragon ranged attack, which a Dragon
 *                                      or a Great Wyrm does whatever its target and distance.
 * @offset 0x42E2FB
 */
bool attacksAsDragon(const Character &character);

/**
 * Queues the active character's Dragon ranged attack, with the attack's reaction and sound.
 *
 * @offset 0x42E53D
 */
void queueDragonRangedAttack();

/**
 * Launches a queued Dragon ranged attack from half the party's height at the target, or along the party's view when
 * there is none.
 *
 * @param cast                          Queued attack.
 * @param spellLevel                    Attacker's Dragon ability level.
 * @param mastery                       Attacker's Dragon ability mastery.
 * @param sprite                        Spell sprite with the attack's object set.
 * @param target                        Monster the attack aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @offset 0x426D8D
 */
void launchDragonRangedAttack(CastSpellInfo *cast, int spellLevel, Mastery mastery, SpriteObject &sprite, Pid target,
                              const AIDirection &direction);

/**
 * @param spellLevel                    Attacker's Dragon ability level.
 * @return                              Damage of the Dragon ranged attack, at every mastery. It rolls no to-hit and
 *                                      `DAMAGE_DRAGON` is never resisted.
 * @offset 0x439740
 */
int dragonRangedAttackDamage(int spellLevel);

/**
 * @param spriteIndex                   Index into `pSpriteObjects`.
 * @return                              Whether the sprite is a Dragon ranged attack in flight.
 */
bool isDragonRangedAttackProjectile(int spriteIndex);

/**
 * Damages what a Dragon ranged attack hit and turns the projectile into its impact, as MM8 does for Fire Bolt's
 * object that the attack flies as.
 *
 * @param spriteIndex                   Index of the projectile in `pSpriteObjects`.
 * @param target                        What the projectile hit.
 * @offset 0x46CDDE
 */
void dragonRangedAttackImpact(int spriteIndex, Pid target);

} // namespace mm8
