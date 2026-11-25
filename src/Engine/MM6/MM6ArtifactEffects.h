#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include "Engine/MM6/MM6ArtifactBonus.h"
#include "Engine/MM6/MM6CombatRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/ItemEnumFunctions.h"

#include "Library/Random/RandomEngine.h"

namespace mm6 {

/**
 * Elemental extra damage of an MM6 relic or enchanted weapon hit. MM6.exe takes it off the monster's hit points as it
 * is. The GrayFace patch sends it through the monster's resistance roll first, and a stoned monster takes none.
 *
 * @param monster                       Monster that was hit.
 * @param type                          Damage channel of the extra damage.
 * @param damage                        Extra damage before resistance.
 * @param resisted                      Whether to apply the GrayFace rule.
 * @param rng                           Game RNG.
 * @return                              Hit points the monster loses on top of the hit.
 */
inline int artifactExtraDamage(const Actor &monster, DamageType type, int damage, bool resisted, RandomEngine &rng) {
    if (!resisted)
        return damage;
    if (monster.buffs[ACTOR_BUFF_STONED].Active())
        return 0;
    return monsterIncomingDamage(monster.monsterInfo, type, damage, rng);
}

/**
 * Extra damage that a weapon's special enchantment adds to a hit.
 */
struct EnchantmentDamage {
    DamageType type = DAMAGE_PHYSICAL;
    int damage = 0;
};

/**
 * @offset 0x431032
 *
 * @param enchantment                   Special enchantment of an MM6 weapon that hit.
 * @param rng                           Game RNG.
 * @return                              Extra damage MM6.exe rolls for it, 0 for an enchantment that adds none. "Of
 *                                      Fire" rolls 1 to 5 and "of Infernos" 16 to 18, whatever their descriptions say.
 */
inline EnchantmentDamage enchantmentDamage(ItemEnchantment enchantment, RandomEngine &rng) {
    switch (enchantment) {
        case ITEM_ENCHANTMENT_OF_COLD: return {DAMAGE_WATER, 3 + rng.random(2)};
        case ITEM_ENCHANTMENT_OF_FROST: return {DAMAGE_WATER, 6 + rng.random(3)};
        case ITEM_ENCHANTMENT_OF_ICE: return {DAMAGE_WATER, 9 + rng.random(4)};
        case ITEM_ENCHANTMENT_OF_SPARKS: return {DAMAGE_AIR, 2 + rng.random(4)};
        case ITEM_ENCHANTMENT_OF_LIGHTNING: return {DAMAGE_AIR, 4 + rng.random(7)};
        case ITEM_ENCHANTMENT_OF_THUNDERBOLTS: return {DAMAGE_AIR, 6 + rng.random(10)};
        case ITEM_ENCHANTMENT_OF_FIRE: return {DAMAGE_FIRE, 1 + rng.random(5)};
        case ITEM_ENCHANTMENT_OF_FLAME: return {DAMAGE_FIRE, 2 + rng.random(11)};
        case ITEM_ENCHANTMENT_OF_INFERNOS: return {DAMAGE_FIRE, 16 + rng.random(3)};
        case ITEM_ENCHANTMENT_OF_POISON: return {DAMAGE_EARTH, 5};
        case ITEM_ENCHANTMENT_OF_VENOM: return {DAMAGE_EARTH, 8};
        case ITEM_ENCHANTMENT_OF_ACID: return {DAMAGE_EARTH, 12};
        case ITEM_ENCHANTMENT_OF_DRAGON: return {DAMAGE_FIRE, 10 + rng.random(11)};
        default: return {};
    }
}

/**
 * @offset 0x432750
 *
 * @param type                          Damage channel of a weapon's elemental extra damage.
 * @return                              Overlay type that MM6.exe draws over the monster for it, for
 *                                      `Actor::AddOnDamageOverlay`.
 */
constexpr int extraDamageOverlay(DamageType type) {
    switch (type) {
        case DAMAGE_WATER: return 5;
        case DAMAGE_AIR: return 6;
        case DAMAGE_EARTH: return 7;
        default: return 8; // Fire.
    }
}

/**
 * @param enchantment                   Special enchantment of an MM6 weapon that hit.
 * @return                              Whether the hit heals the attacker by a fifth of its damage, as Vampiric and "of
 *                                      Darkness" weapons do.
 */
constexpr bool enchantmentDrainsLife(ItemEnchantment enchantment) {
    return enchantment == ITEM_ENCHANTMENT_VAMPIRIC || enchantment == ITEM_ENCHANTMENT_OF_DARKNESS;
}

/**
 * Applies what one MM6 weapon does when its hit lands, apart from the hit's own damage: first what the weapon is, then
 * its special enchantment. Mordred and the life-draining enchantments heal the attacker by a fifth of the hit while the
 * monster still stands. Hades adds 20 Poison, Ares 30 Fire and Artemis 20 Electricity damage, and the elemental
 * enchantments add their `enchantmentDamage`.
 *
 * @param character                     Attacking character.
 * @param weapon                        Weapon in one of the character's hands, or the bow that shot the arrow.
 * @param monster                       Monster that was hit, its hit points don't change here.
 * @param hitDamage                     Damage of the hit itself, after the monster's resistance.
 * @param extraSoFar                    Extra damage that the other hand already added.
 * @param resisted                      Whether extra damage goes through the monster's resistance, see
 *                                      `artifactExtraDamage`.
 * @param rng                           Game RNG.
 * @param[out] overlays                 Gets the `extraDamageOverlay` of each extra damage dealt. With `resisted`,
 *                                      extra damage that comes to nothing draws none, as in the GrayFace patch.
 * @return                              Extra damage the monster takes on top of the hit.
 */
inline int weaponHitEffects(Character &character, const Item &weapon, const Actor &monster, int hitDamage, int extraSoFar,
                            bool resisted, RandomEngine &rng, std::vector<int> *overlays) {
    int extra = 0;
    auto drainLife = [&] {
        if (monster.hp - hitDamage - extraSoFar - extra > 0)
            character.health = std::min(character.health + hitDamage / 5, character.GetMaxHealth());
    };
    auto addDamage = [&](DamageType type, int damage) {
        const int dealt = artifactExtraDamage(monster, type, damage, resisted, rng);
        if (dealt > 0 || !resisted)
            overlays->push_back(extraDamageOverlay(type));
        extra += dealt;
    };
    switch (std::to_underlying(weapon.itemId)) {
        case 400: // Mordred.
            drainLife();
            break;
        case 415: // Hades.
            addDamage(DAMAGE_EARTH, 20);
            break;
        case 416: // Ares.
            addDamage(DAMAGE_FIRE, 30);
            break;
        case 420: // Artemis.
            addDamage(DAMAGE_AIR, 20);
            break;
        default:
            break;
    }
    if (enchantmentDrainsLife(weapon.specialEnchantment))
        drainLife();
    if (const EnchantmentDamage bonus = enchantmentDamage(weapon.specialEnchantment, rng); bonus.damage > 0)
        addDamage(bonus.type, bonus.damage);
    return extra;
}

/**
 * Applies `weaponHitEffects` for each hand of a character whose melee hit landed, off hand first, as MM6.exe's melee
 * hit routine does.
 *
 * @offset 0x430F6B
 *
 * @param character                     Attacking character.
 * @param monster                       Monster that was hit.
 * @param hitDamage                     Damage of the hit itself, after the monster's resistance.
 * @param resisted                      Whether extra damage goes through the monster's resistance.
 * @param rng                           Game RNG.
 * @param[out] overlays                 Gets the overlay of each extra damage dealt, see `weaponHitEffects`.
 * @return                              Extra damage the monster takes on top of the hit.
 */
inline int weaponMeleeHit(Character &character, const Actor &monster, int hitDamage, bool resisted, RandomEngine &rng,
                          std::vector<int> *overlays) {
    int extra = 0;
    for (ItemSlot slot : {ITEM_SLOT_OFF_HAND, ITEM_SLOT_MAIN_HAND})
        if (InventoryConstEntry weapon = character.inventory.functionalEntry(slot))
            extra += weaponHitEffects(character, *weapon, monster, hitDamage, extra, resisted, rng, overlays);
    return extra;
}

/**
 * Takes the hit points that Hades drains from its wielder, as MM6.exe's regeneration routine does once per step. The
 * wielder falls unconscious below 0 hit points, not at 0, and dies once hit points plus Endurance drop below 1.
 *
 * @offset 0x487F74
 *
 * @param character                     Character who wields Hades, neither dead nor eradicated.
 * @param steps                         Five-minute regeneration steps that passed.
 * @param now                           Current game time.
 */
inline void drainHadesWielder(Character &character, int steps, Time now) {
    character.health -= steps;
    if (character.health < 0 && !character.conditions.has(CONDITION_UNCONSCIOUS))
        character.conditions.set(CONDITION_UNCONSCIOUS, now);
    if (character.health + character.GetBaseEndurance() < 1 && !character.conditions.has(CONDITION_DEAD))
        character.conditions.set(CONDITION_DEAD, now);
}

/**
 * @param character                     MM6 caster.
 * @param school                        Magic skill of the spell being cast.
 * @param level                         Skill level the cast would use, with any school enchantment already added.
 * @return                              Skill level the cast uses, half again as high when an artifact boosts the
 *                                      school, see `boostsSpellSchool`.
 */
inline int artifactSpellSkillLevel(const Character &character, Skill school, int level) {
    for (ItemSlot slot : allItemSlots())
        if (InventoryConstEntry item = character.inventory.functionalEntry(slot); item && boostsSpellSchool(item->itemId, slot, school))
            return level + level / 2;
    return level;
}

} // namespace mm6
