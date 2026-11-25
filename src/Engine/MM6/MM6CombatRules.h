#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

#include "Engine/MM6/MM6MonsterDamage.h"
#include "Engine/MM6/MM6SpellEffectGuard.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"

#include "Library/Random/RandomEngine.h"

#include "Media/Audio/AudioPlayer.h"

namespace mm6 {

/**
 * @offset 0x409170
 * @param actor                         Monster considered by Armageddon's damage or panic.
 * @return                              Whether its native state and buffs permit Armageddon to affect it.
 */
inline bool armageddonAffectsActor(const Actor &actor) {
    return actor.aiState != Dying && actor.aiState != Dead && actor.aiState != Summoned &&
        !actor.buffs[ACTOR_BUFF_STONED].Active() && !actor.buffs[ACTOR_BUFF_PARALYZED].Active();
}


/**
 * Refuses an MM6 party attack whose projectile is a spell with no verified damage, before
 * `Actor::DamageMonsterFromParty` touches the monster, the party or the RNG.
 *
 * @param projectile                    Projectile that hit the monster, or `nullptr` for a melee attack.
 */
inline void requireVerifiedPartyAttack(const SpriteObject *projectile) {
    if (projectile && projectile->uSpellID != SPELL_BOW_ARROW && projectile->uSpellID != SPELL_BLASTER_PROJECTILE &&
        projectile->uSpellID != SPELL_101)
        requireVerifiedSpellEffect(GameTitle::MM6, projectile->uSpellID, SpellEffectSource::Damage);
}

/**
 * @offset 0x422D92
 *
 * @param targetDistance                Distance from the party to the target when the projectile is launched.
 * @return                              The byte MM6 keeps on a party projectile for its hit roll, the low byte of the
 *                                      rounded distance.
 */
inline int projectileDistanceByte(float targetDistance) {
    return static_cast<int>(std::lround(targetDistance)) & 0xFF;
}

/**
 * @offset 0x431505
 *
 * @param mastery                       Blaster mastery of the character who fired the bolt.
 * @param distanceByte                  The bolt's distance byte, see `projectileDistanceByte`.
 * @return                              Range factor of the bolt's hit roll. The roll knows 2 and 3 as medium and long
 *                                      range, 0 as melee, and anything else as short range.
 */
constexpr int blasterRangeFactor(Mastery mastery, int distanceByte) {
    return mastery >= MASTERY_EXPERT ? 1 : distanceByte;
}

/**
 * MM6 roll for an effect that a monster can shrug off, such as a stun. A resistance of 200 or more is immunity.
 * Otherwise the effect lands when a roll below the monster's level plus its resistance plus 30 stays under 30.
 *
 * @offset 0x421E90
 *
 * @param monster                       Monster the effect lands on.
 * @param type                          Damage channel whose resistance the effect rolls against.
 * @param rng                           Game RNG.
 * @return                              Whether the effect takes hold.
 */
inline bool monsterFailsEffectRoll(const MonsterInfo &monster, DamageType type, RandomEngine &rng) {
    const int resistance = monsterResistanceToDamage(monster, type);
    if (resistance >= 200)
        return false;
    return rng.random(monster.level + resistance + 30) < 30;
}

/**
 * @offset 0x431377
 *
 * @param character                     Character whose melee hit landed.
 * @param monster                       Monster that was hit.
 * @param rng                           Game RNG.
 * @return                              Whether the hit stuns the monster. Only a worn "of Force" item stuns in MM6.exe,
 *                                      Master Staff and Mace never do, and the monster resists with Magic.
 */
inline bool meleeHitStuns(const Character &character, const MonsterInfo &monster, RandomEngine &rng) {
    return character.GetSpecialItemBonus(ITEM_ENCHANTMENT_OF_FORCE) && monsterFailsEffectRoll(monster, DAMAGE_MAGIC, rng);
}

/**
 * Refuses an MM6 monster spell whose effect is not verified.
 *
 * @param monster                       Attacking monster.
 * @param ability                       Which of its abilities hit.
 */
inline void requireVerifiedMonsterSpellAbility(const Actor &monster, ActorAbility ability) {
    if (ability == ABILITY_SPELL1)
        requireVerifiedSpellEffect(GameTitle::MM6, monster.monsterInfo.spell1Id, SpellEffectSource::Monster);
    if (ability == ABILITY_SPELL2)
        requireVerifiedSpellEffect(GameTitle::MM6, monster.monsterInfo.spell2Id, SpellEffectSource::Monster);
}

/**
 * Refuses an MM6 monster hit on a character that could reach an unverified spell or damage channel anywhere in
 * `DamageCharacterFromMonster`, before that function touches the party, the monster or the RNG.
 *
 * @param monster                       Attacking monster.
 * @param ability                       Which of its abilities hit.
 * @param party                         Party characters, one of them takes the hit.
 */
inline void requireVerifiedMonsterHit(const Actor &monster, ActorAbility ability, std::span<const Character> party) {
    requireVerifiedMonsterSpellAbility(monster, ability);
    const DamageType type = monster.abilityDamageType(ability);
    requireVerifiedCharacterDamage(GameTitle::MM6, type);
    if (std::ranges::any_of(party, [](const Character &character) {
            return character.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active();
        }))
        requireVerifiedMonsterDamage(GameTitle::MM6, type); // Pain reflection sends the damage back to the monster.
}

/**
 * Refuses an MM6 monster hit on another monster that could reach an unverified spell or damage channel, before
 * `Actor::ActorDamageFromMonster` touches either monster or the RNG.
 *
 * @param attacker                      Attacking monster.
 * @param ability                       Which of its abilities hit.
 */
inline void requireVerifiedMonsterOnMonsterHit(const Actor &attacker, ActorAbility ability) {
    requireVerifiedMonsterSpellAbility(attacker, ability);
    requireVerifiedMonsterDamage(GameTitle::MM6, attacker.abilityDamageType(ability));
}

/**
 * MM6 resistance of a character to a damage channel, summed as the original character damage routine sums it. Fire,
 * Electricity, Cold and Poison add items, a party protection buff and a hired Enchanter. Magic adds only its party
 * buff, and Energy has no resistance at all.
 *
 * @param character                     Character taking the hit.
 * @param type                          Damage channel other than physical.
 * @param party                         Party whose protection buffs add to the resistance.
 * @param enchanterBonus                Resistance that a hired Enchanter gives.
 * @return                              Resistance for the damage roll.
 */
inline int characterResistance(const Character &character, DamageType type, const Party &party, int enchanterBonus) {
    auto element = [&](int base, int bonus, Attribute attribute, PartyBuff buff) {
        return base + bonus + character.GetItemsBonus(attribute) + party.pPartyBuffs[buff].power + enchanterBonus;
    };
    switch (type) {
        case DAMAGE_FIRE:
            return element(character.sResFireBase, character.sResFireBonus, ATTRIBUTE_RESIST_FIRE, PARTY_BUFF_RESIST_FIRE);
        case DAMAGE_AIR:
            return element(character.sResAirBase, character.sResAirBonus, ATTRIBUTE_RESIST_AIR, PARTY_BUFF_RESIST_AIR);
        case DAMAGE_WATER:
            return element(character.sResWaterBase, character.sResWaterBonus, ATTRIBUTE_RESIST_WATER, PARTY_BUFF_RESIST_WATER);
        case DAMAGE_EARTH: // The shared runtime keeps MM6 Poison resistance in its Body fields.
            return element(character.sResBodyBase, character.sResBodyBonus, ATTRIBUTE_RESIST_BODY, PARTY_BUFF_RESIST_BODY);
        case DAMAGE_MAGIC:
            return character.sResMagicBase + character.sResMagicBonus + party.pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power;
        case DAMAGE_ENERGY:
            return 0;
        default:
            throw std::runtime_error("MM6 has no character resistance for this damage channel");
    }
}

/**
 * MM6 resistance roll for damage that reaches a character. The hit is halved up to four times while a roll below
 * luck bonus plus resistance plus 30 reaches 30. Unlike MM7, the roll runs even when luck and resistance add up to
 * nothing.
 *
 * @param damage                        Incoming damage.
 * @param luckBonus                     Character's luck bonus.
 * @param resistance                    Character's resistance to the damage channel.
 * @param rng                           Game RNG.
 * @return                              Damage after resistance.
 */
inline int resistedDamage(int damage, int luckBonus, int resistance, RandomEngine &rng) {
    const int divider = luckBonus + resistance + 30;
    for (int i = 0; i < 4 && divider > 0; i++) {
        if (rng.random(divider) < 30)
            break;
        damage /= 2;
    }
    return damage;
}

/**
 * MM6 rule for damage that reaches a character, from the original character damage routine. Physical damage passes
 * unchanged, every other channel goes through `resistedDamage`.
 *
 * @param character                     Character taking the hit.
 * @param type                          Damage channel.
 * @param damage                        Incoming damage.
 * @param rng                           Game RNG.
 * @return                              Damage after resistance.
 */
inline int characterIncomingDamage(const Character &character, DamageType type, int damage, RandomEngine &rng) {
    requireVerifiedCharacterDamage(GameTitle::MM6, type);
    if (type == DAMAGE_PHYSICAL)
        return damage;

    const int enchanterBonus = CheckHiredNPCSpeciality(NPC_PROFESSION_ENCHANTER) ? 20 : 0;
    return resistedDamage(damage, character.GetParameterBonus(character.GetActualLuck()),
                          characterResistance(character, type, *pParty, enchanterBonus), rng);
}

/**
 * MM6 rule for damage that reaches a monster, from the original monster damage routine. A resistance of 200 or more
 * is immunity, a lower one goes through `resistedDamage` with no luck bonus.
 *
 * @param monster                       Monster taking the hit.
 * @param type                          Damage channel, see `monsterResistanceToDamage`.
 * @param damage                        Incoming damage.
 * @param rng                           Game RNG.
 * @return                              Damage after resistance.
 */
inline int monsterIncomingDamage(const MonsterInfo &monster, DamageType type, int damage, RandomEngine &rng) {
    const int resistance = monsterResistanceToDamage(monster, type);
    if (resistance >= 200)
        return 0;
    return resistedDamage(damage, 0, resistance, rng);
}

/**
 * Breaks an item for a successful MM6 break-item special attack. MM6 has no hardened items. The original portrait
 * animation for this effect is not mapped, the shared one has no MM6 icon frames.
 *
 * @param character                     Character whose item breaks.
 * @param item                          Item to break.
 */
inline void breakItem(Character *character, Item *item) {
    character->playReaction(SPEECH_ITEM_BROKEN);
    item->SetBroken();
    pAudioPlayer->playUISound(SOUND_metal_vs_metal03h);
}

/**
 * Points that hired Arms Masters, Weapons Masters and Squires add to every weapon skill of every character, as
 * `npcprof.txt` describes them. MM6.exe adds them where the attack, melee damage and shooting bonuses read the weapon
 * skill (0x483930).
 *
 * @return                              2 for an Arms Master, 3 for a Weapons Master and 2 for a Squire, summed.
 */
inline int weaponSkillHirelingBonus() {
    int bonus = 0;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_ARMS_MASTER))
        bonus += 2;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_WEAPONS_MASTER))
        bonus += 3;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_SQUIRE))
        bonus += 2;
    return bonus;
}

/**
 * Points that a hired Squire adds to every skill term of the armor class bonus, armor, shield and Expert staff alike,
 * as MM6.exe adds them (0x483C66).
 *
 * @return                              2 with a Squire, 0 without.
 */
inline int armorSkillHirelingBonus() {
    return CheckHiredNPCSpeciality(NPC_PROFESSION_SQUIRE) ? 2 : 0;
}

/**
 * Recovery penalty of worn body armor or a shield, as MM6.exe adds it to the attack recovery (0x481A80). Leather, chain,
 * plate and shields alike lose half of the penalty at Expert and all of it at Master.
 *
 * @param penalty                       Penalty of the armor kind at Novice.
 * @param mastery                       Mastery of the armor's own skill.
 * @return                              The penalty that applies at `mastery`.
 */
inline Duration armorRecoveryPenalty(Duration penalty, Mastery mastery) {
    if (mastery >= MASTERY_MASTER)
        return 0_ticks;
    if (mastery == MASTERY_EXPERT)
        return Duration::fromTicks(penalty.ticks() / 2);
    return penalty;
}

/**
 * Shortens a recovery the way the GrayFace patch makes the MM6 "Increases rate of Recovery" enchantment work
 * (`IncreaseRecoveryRateProc`, applied when a recovery starts).
 *
 * @param recovery                      Recovery the character is about to start.
 * @param bonus                         Enchantment strength in percent, 0 without the enchantment.
 * @return                              `recovery` divided by `1 + bonus / 100`, rounded to the nearest tick.
 */
inline Duration recoveryShortenedByEnchant(Duration recovery, int bonus) {
    const int64_t rate = 100 + bonus;
    return Duration::fromTicks((recovery.ticks() * 100 + rate / 2) / rate);
}

}  // namespace mm6
