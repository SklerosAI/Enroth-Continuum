#pragma once

#include <stdexcept>
#include <utility>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Spells/SpellEnums.h"

#include "Core/Time/Duration.h"

#include "Library/Random/RandomEngine.h"

namespace mm6 {

// MM6 spell IDs whose shared SpellId names a different MM7 spell or none.
inline constexpr SpellId SPELL_FLAME_ARROW = static_cast<SpellId>(2);
inline constexpr SpellId SPELL_FIRE_BOLT = static_cast<SpellId>(4);
inline constexpr SpellId SPELL_STATIC_CHARGE = static_cast<SpellId>(13);
inline constexpr SpellId SPELL_SPARKS = static_cast<SpellId>(15);
inline constexpr SpellId SPELL_LIGHTNING_BOLT = static_cast<SpellId>(18);
inline constexpr SpellId SPELL_ICE_BOLT = static_cast<SpellId>(28);
inline constexpr SpellId SPELL_MAGIC_ARROW = static_cast<SpellId>(35);
inline constexpr SpellId SPELL_SPIRIT_ARROW = static_cast<SpellId>(45);
inline constexpr SpellId SPELL_FEATHER_FALL = static_cast<SpellId>(16);
inline constexpr SpellId SPELL_JUMP = static_cast<SpellId>(19);
inline constexpr SpellId SPELL_FLY = static_cast<SpellId>(21);
inline constexpr SpellId SPELL_WATER_WALK = static_cast<SpellId>(27);
inline constexpr SpellId SPELL_ENCHANT_ITEM = static_cast<SpellId>(29);
inline constexpr SpellId SPELL_PROTECTION_FROM_MAGIC = static_cast<SpellId>(36);
inline constexpr SpellId SPELL_BLESS = static_cast<SpellId>(46);
inline constexpr SpellId SPELL_HEALING_TOUCH = static_cast<SpellId>(47);
inline constexpr SpellId SPELL_HEROISM = static_cast<SpellId>(51);
inline constexpr SpellId SPELL_CURE_WOUNDS = static_cast<SpellId>(71);
inline constexpr SpellId SPELL_GOLDEN_TOUCH = static_cast<SpellId>(79);
inline constexpr SpellId SPELL_HASTE = static_cast<SpellId>(5);
inline constexpr SpellId SPELL_FIREBALL = static_cast<SpellId>(6);
inline constexpr SpellId SPELL_RING_OF_FIRE = static_cast<SpellId>(7);
inline constexpr SpellId SPELL_FIRE_BLAST = static_cast<SpellId>(8);
inline constexpr SpellId SPELL_METEOR_SHOWER = static_cast<SpellId>(9);
inline constexpr SpellId SPELL_INFERNO = static_cast<SpellId>(10);
inline constexpr SpellId SPELL_INCINERATE = static_cast<SpellId>(11);
inline constexpr SpellId SPELL_SHIELD = static_cast<SpellId>(17);
inline constexpr SpellId SPELL_IMPLOSION = static_cast<SpellId>(20);
inline constexpr SpellId SPELL_STARBURST = static_cast<SpellId>(22);
inline constexpr SpellId SPELL_AWAKEN = static_cast<SpellId>(23);
inline constexpr SpellId SPELL_COLD_BEAM = static_cast<SpellId>(24);
inline constexpr SpellId SPELL_POISON_SPRAY = static_cast<SpellId>(26);
inline constexpr SpellId SPELL_ACID_BURST = static_cast<SpellId>(30);
inline constexpr SpellId SPELL_ICE_BLAST = static_cast<SpellId>(32);
inline constexpr SpellId SPELL_STUN = static_cast<SpellId>(34);
inline constexpr SpellId SPELL_DEADLY_SWARM = static_cast<SpellId>(37);
inline constexpr SpellId SPELL_STONE_SKIN = static_cast<SpellId>(38);
inline constexpr SpellId SPELL_BLADES = static_cast<SpellId>(39);
inline constexpr SpellId SPELL_STONE_TO_FLESH = static_cast<SpellId>(40);
inline constexpr SpellId SPELL_ROCK_BLAST = static_cast<SpellId>(41);
inline constexpr SpellId SPELL_TURN_TO_STONE = static_cast<SpellId>(42);
inline constexpr SpellId SPELL_DEATH_BLOSSOM = static_cast<SpellId>(43);
inline constexpr SpellId SPELL_MASS_DISTORTION = static_cast<SpellId>(44);
inline constexpr SpellId SPELL_LUCKY_DAY = static_cast<SpellId>(48);
inline constexpr SpellId SPELL_REMOVE_CURSE = static_cast<SpellId>(49);
inline constexpr SpellId SPELL_GUARDIAN_ANGEL = static_cast<SpellId>(50);
inline constexpr SpellId SPELL_TURN_UNDEAD = static_cast<SpellId>(52);
inline constexpr SpellId SPELL_RAISE_DEAD = static_cast<SpellId>(53);
inline constexpr SpellId SPELL_SHARED_LIFE = static_cast<SpellId>(54);
inline constexpr SpellId SPELL_RESURRECTION = static_cast<SpellId>(55);
inline constexpr SpellId SPELL_MEDITATION = static_cast<SpellId>(56);
inline constexpr SpellId SPELL_REMOVE_FEAR = static_cast<SpellId>(57);
inline constexpr SpellId SPELL_MIND_BLAST = static_cast<SpellId>(58);
inline constexpr SpellId SPELL_PRECISION = static_cast<SpellId>(59);
inline constexpr SpellId SPELL_CURE_PARALYSIS = static_cast<SpellId>(60);
inline constexpr SpellId SPELL_CHARM = static_cast<SpellId>(61);
inline constexpr SpellId SPELL_MASS_FEAR = static_cast<SpellId>(62);
inline constexpr SpellId SPELL_FEEBLEMIND = static_cast<SpellId>(63);
inline constexpr SpellId SPELL_CURE_INSANITY = static_cast<SpellId>(64);
inline constexpr SpellId SPELL_PSYCHIC_SHOCK = static_cast<SpellId>(65);
inline constexpr SpellId SPELL_TELEKINESIS = static_cast<SpellId>(66);
inline constexpr SpellId SPELL_HARM = static_cast<SpellId>(70);
inline constexpr SpellId SPELL_CURE_POISON = static_cast<SpellId>(72);
inline constexpr SpellId SPELL_SPEED = static_cast<SpellId>(73);
inline constexpr SpellId SPELL_CURE_DISEASE = static_cast<SpellId>(74);
inline constexpr SpellId SPELL_POWER = static_cast<SpellId>(75);
inline constexpr SpellId SPELL_FLYING_FIST = static_cast<SpellId>(76);
inline constexpr SpellId SPELL_POWER_CURE = static_cast<SpellId>(77);
inline constexpr SpellId SPELL_CREATE_FOOD = static_cast<SpellId>(78);
inline constexpr SpellId SPELL_DISPEL_MAGIC = static_cast<SpellId>(80);
inline constexpr SpellId SPELL_SLOW = static_cast<SpellId>(81);
inline constexpr SpellId SPELL_DESTROY_UNDEAD = static_cast<SpellId>(82);
inline constexpr SpellId SPELL_DAY_OF_GODS = static_cast<SpellId>(83);
inline constexpr SpellId SPELL_PRISMATIC_LIGHT = static_cast<SpellId>(84);
inline constexpr SpellId SPELL_HOUR_OF_POWER = static_cast<SpellId>(85);
inline constexpr SpellId SPELL_PARALYZE = static_cast<SpellId>(86);
inline constexpr SpellId SPELL_SUN_RAY = static_cast<SpellId>(87);
inline constexpr SpellId SPELL_DIVINE_INTERVENTION = static_cast<SpellId>(88);
inline constexpr SpellId SPELL_REANIMATE = static_cast<SpellId>(89);
inline constexpr SpellId SPELL_TOXIC_CLOUD = static_cast<SpellId>(90);
inline constexpr SpellId SPELL_MASS_CURSE = static_cast<SpellId>(91);
inline constexpr SpellId SPELL_SHRAPMETAL = static_cast<SpellId>(92);
inline constexpr SpellId SPELL_SHRINKING_RAY = static_cast<SpellId>(93);
inline constexpr SpellId SPELL_DAY_OF_PROTECTION = static_cast<SpellId>(94);
inline constexpr SpellId SPELL_FINGER_OF_DEATH = static_cast<SpellId>(95);
inline constexpr SpellId SPELL_MOON_RAY = static_cast<SpellId>(96);
inline constexpr SpellId SPELL_DRAGON_BREATH = static_cast<SpellId>(97);
inline constexpr SpellId SPELL_ARMAGEDDON = static_cast<SpellId>(98);
inline constexpr SpellId SPELL_DARK_CONTAINMENT = static_cast<SpellId>(99);

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether this is one of the MM6 attack spells that launch their own projectile
 *                                      at a monster and whose damage `playerSpellDamage` rolls.
 */
inline bool isPlayerAttackSpell(SpellId spell) {
    return spell == SPELL_FLAME_ARROW || spell == SPELL_FIRE_BOLT || spell == SPELL_STATIC_CHARGE || spell == SPELL_SPARKS ||
           spell == SPELL_LIGHTNING_BOLT || spell == SPELL_ICE_BOLT || spell == SPELL_MAGIC_ARROW || spell == SPELL_SPIRIT_ARROW;
}

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether a hit by this spell on a monster rolls its damage with
 *                                      `playerSpellDamage`. These are the attack spells of `isPlayerAttackSpell`
 *                                      and the spells of the other schools that fly, explode or burn in place.
 */
inline bool isPlayerDamageSpell(SpellId spell) {
    if (isPlayerAttackSpell(spell))
        return true;
    switch (std::to_underlying(spell)) {
        case 6: case 7: case 8: case 9: case 10: case 11: case 20: case 22: case 24: case 26: case 30: case 32:
        case 34: case 37: case 39: case 41: case 43: case 44: case 58: case 65: case 70: case 76: case 82: case 84: case 87:
        case 90: case 92: case 97: case 98: case 99:
            return true;
        default:
            return false;
    }
}

/**
 * @offset 0x422000
 * @param spell                         MM6 spell ID.
 * @return                              Whether the spell asks for an item in the caster's backpack, as Enchant Item
 *                                      and Golden Touch do.
 */
inline bool isItemTargetSpell(SpellId spell) {
    return spell == SPELL_ENCHANT_ITEM || spell == SPELL_GOLDEN_TOUCH;
}

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether a hit by this spell rolls to hit against the monster's armor class, as
 *                                      arrows do. The other attack spells always hit.
 */
inline bool playerSpellRollsToHit(SpellId spell) {
    return spell == SPELL_FLAME_ARROW || spell == SPELL_MAGIC_ARROW || spell == SPELL_SPIRIT_ARROW || spell == SPELL_BLADES;
}

/**
 * @param object                        Object of an MM6 player attack spell in flight.
 * @return                              Whether it hits and vanishes like an arrow instead of turning into its impact
 *                                      object. These are the Flame Arrow, Magic Arrow and Spirit Arrow objects.
 */
inline bool isArrowObject(SpriteId object) {
    const int id = std::to_underlying(object);
    return id == 1010 || id == 4010 || id == 5000;
}

/**
 * Damage of one hit by an MM6 player attack spell on a monster, before the monster's resistance.
 *
 * @offset 0x47F0A0
 *
 * @param spell                         Damage spell, see `isPlayerDamageSpell`.
 * @param spellLevel                    Caster's spell level.
 * @param monsterHp                     Hit points the monster has left, Mass Distortion takes a share of them.
 * @param rng                           Game RNG.
 * @return                              Rolled damage.
 */
inline int playerSpellDamage(SpellId spell, int spellLevel, int monsterHp, RandomEngine &rng) {
    if (spell == SPELL_FLAME_ARROW) return rng.randomDice(1, 8);
    if (spell == SPELL_FIRE_BOLT) return rng.randomDice(spellLevel, 4);
    if (spell == SPELL_STATIC_CHARGE) return 2 + rng.random(5);
    if (spell == SPELL_SPARKS) return spellLevel + 2;
    if (spell == SPELL_LIGHTNING_BOLT) return rng.randomDice(spellLevel, 8);
    if (spell == SPELL_ICE_BOLT) return rng.randomDice(spellLevel, 7);
    if (spell == SPELL_MAGIC_ARROW) return 3 + rng.random(6);
    if (spell == SPELL_SPIRIT_ARROW) return rng.randomDice(1, 6);
    if (spell == SPELL_FIREBALL) return rng.randomDice(spellLevel, 6);
    if (spell == SPELL_RING_OF_FIRE) return spellLevel + 6;
    if (spell == SPELL_FIRE_BLAST) return 4 + rng.randomDice(spellLevel, 3);
    if (spell == SPELL_METEOR_SHOWER) return spellLevel + 8;
    if (spell == SPELL_INFERNO) return spellLevel + 12;
    if (spell == SPELL_INCINERATE) return 15 + rng.randomDice(spellLevel, 15);
    if (spell == SPELL_IMPLOSION) return 10 + rng.randomDice(spellLevel, 10);
    if (spell == SPELL_STARBURST) return spellLevel + 20;
    if (spell == SPELL_COLD_BEAM) return rng.randomDice(2, 3);
    if (spell == SPELL_POISON_SPRAY) return 2 + rng.randomDice(spellLevel, 2);
    if (spell == SPELL_ACID_BURST) return 9 + rng.randomDice(spellLevel, 9) - spellLevel; // Each die is 0 to 8 in MM6.exe.
    if (spell == SPELL_ICE_BLAST) return 12 + rng.randomDice(spellLevel, 2);
    if (spell == SPELL_STUN) return 0;
    if (spell == SPELL_DEADLY_SWARM) return 5 + rng.randomDice(spellLevel, 3);
    if (spell == SPELL_BLADES) return rng.randomDice(spellLevel, 5);
    if (spell == SPELL_ROCK_BLAST) return rng.randomDice(spellLevel, 8);
    if (spell == SPELL_DEATH_BLOSSOM) return spellLevel + 20;
    if (spell == SPELL_MASS_DISTORTION) return (2 * spellLevel + 25) * monsterHp / 100;
    if (spell == SPELL_MIND_BLAST) return 5 + rng.randomDice(spellLevel, 2);
    if (spell == SPELL_PSYCHIC_SHOCK) return 12 + rng.randomDice(spellLevel, 12);
    if (spell == SPELL_HARM) return 8 + rng.randomDice(spellLevel, 2);
    if (spell == SPELL_FLYING_FIST) return 30 + rng.randomDice(spellLevel, 5);
    if (spell == SPELL_DESTROY_UNDEAD) return 16 + rng.randomDice(spellLevel, 16);
    if (spell == SPELL_PRISMATIC_LIGHT) return spellLevel + 25;
    if (spell == SPELL_SUN_RAY) return 20 + rng.randomDice(spellLevel, 20);
    if (spell == SPELL_TOXIC_CLOUD) return 25 + rng.randomDice(spellLevel, 10);
    if (spell == SPELL_SHRAPMETAL) return 6 + rng.randomDice(spellLevel, 6);
    if (spell == SPELL_DRAGON_BREATH) return rng.randomDice(spellLevel, 25);
    if (spell == SPELL_ARMAGEDDON || spell == SPELL_DARK_CONTAINMENT) return spellLevel + 50;
    throw std::runtime_error("MM6 player spell damage is not verified");
}

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether the MM6 player cast of this spell runs in the MM6 branch of `castSpell`
 *                                      instead of the shared MM7 case with the same ID.
 */
inline bool hasOwnPlayerCast(SpellId spell) {
    return spell == SPELL_FEATHER_FALL || spell == SPELL_JUMP || spell == SPELL_FLY || isPlayerAttackSpell(spell) ||
           spell == SPELL_PROTECTION_FROM_MAGIC || spell == SPELL_BLESS || spell == SPELL_HEALING_TOUCH ||
           spell == SPELL_HEROISM || spell == SPELL_CURE_WOUNDS || spell == SPELL_ENCHANT_ITEM || spell == SPELL_GOLDEN_TOUCH;
}

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether `castElementalSpell` runs the player cast of this spell.
 */
inline bool isElementalCast(SpellId spell) {
    switch (std::to_underlying(spell)) {
        case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 17: case 20: case 22: case 23: case 24:
        case 26: case 30: case 32: case 34: case 37: case 38: case 39: case 40: case 41: case 42: case 43: case 44:
        case 48: case 49: case 50: case 52: case 53: case 54: case 55: case 56: case 57: case 58: case 59: case 60:
        case 61: case 62: case 63: case 64: case 65: case 66: case 70: case 72: case 73: case 74: case 75: case 76: case 77:
        case 78: case 80: case 81: case 82: case 83: case 84: case 85: case 86: case 87: case 88:
        case 89: case 90: case 91: case 92: case 93: case 94: case 95: case 96: case 97: case 98: case 99:
            return true;
        default:
            return false;
    }
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @return                              1, 2 or 3, the multiplier MM6 spells apply to the skill level by mastery.
 */
inline int masteryRank(Mastery mastery) {
    switch (mastery) {
        case MASTERY_NOVICE: return 1;
        case MASTERY_EXPERT: return 2;
        case MASTERY_MASTER: return 3;
        default: break;
    }
    throw std::runtime_error("MM6 has no Grandmaster rank");
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param spellLevel                    Caster's spell level.
 * @return                              How long MM6 Fly, Water Walk and Feather Fall last: 5 minutes per level at
 *                                      Normal, 10 at Expert and an hour at Master.
 */
inline Duration travelBuffDuration(Mastery mastery, int spellLevel) {
    switch (masteryRank(mastery)) {
        case 1: return Duration::fromMinutes(5 * spellLevel);
        case 2: return Duration::fromMinutes(10 * spellLevel);
        default: return Duration::fromHours(spellLevel);
    }
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param spellLevel                    Caster's spell level.
 * @return                              How long MM6 Bless and Heroism last: 64 minutes plus 5 minutes per level, or 15
 *                                      at Master.
 */
inline Duration blessAndHeroismDuration(Mastery mastery, int spellLevel) {
    return Duration::fromMinutes(64 + (masteryRank(mastery) == 3 ? 15 : 5) * spellLevel);
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param rng                           Game RNG.
 * @return                              Hit points that MM6 Healing Touch restores, 2d3 plus 1, 3 or 5 by mastery.
 */
inline int healingTouchAmount(Mastery mastery, RandomEngine &rng) {
    return rng.randomDice(2, 3) + 2 * masteryRank(mastery) - 1;
}

}  // namespace mm6
