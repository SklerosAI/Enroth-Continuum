#pragma once

#include <stdexcept>

#include "Engine/GameTitle.h"
#include "Engine/MM6/MM6MonsterSpellEffect.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm6 {

enum class SpellEffectSource {
    PlayerQueue,
    Event,
    Monster,
    Damage
};

/**
 * @param spell                         MM6 spell ID.
 * @return                              Whether a player cast of this spell from the spellbook has a verified target,
 *                                      cost, recovery and effect. These are the attack spells of `isPlayerAttackSpell`,
 *                                      the Fire, Air, Water and Earth spells of `isElementalCast`, the travel spells
 *                                      Feather Fall, Jump, Fly and Water Walk, and the support spells Torch Light,
 *                                      Wizard Eye, the five protections, Enchant Item, Bless, Healing Touch, Heroism,
 *                                      Cure Weakness, First Aid and Cure Wounds.
 */
inline bool isVerifiedPlayerSpell(SpellId spell) {
    if (isPlayerAttackSpell(spell) || isElementalCast(spell))
        return true;
    switch (static_cast<int>(spell)) {
        case 1:
        case 3:
        case 12:
        case 14:
        case 16:
        case 19:
        case 21:
        case 25:
        case 27:
        case 29:
        case 36:
        case 46:
        case 47:
        case 51:
        case 67:
        case 68:
        case 69:
        case 71:
            return true;
        default:
            return false;
    }
}

/**
 * @param spell                         MM6 spell ID from an event's CastSpell.
 * @return                              Whether an event cast of this spell launches a projectile with a verified
 *                                      launch, impact and damage. These are Flame Arrow, Fireball, Static Charge,
 *                                      Sparks, Cold Beam, Ice Bolt, Ice Blast, Magic Arrow, Rock Blast and Toxic Cloud.
 */
inline bool isEventProjectileSpell(SpellId spell) {
    switch (static_cast<int>(spell)) {
        case 2:
        case 6:
        case 13:
        case 15:
        case 24:
        case 28:
        case 32:
        case 35:
        case 41:
        case 90:
            return true;
        default:
            return false;
    }
}

/**
 * @param spell                         MM6 spell ID from an event's CastSpell.
 * @return                              Whether an event cast of this spell has a verified effect. These are the
 *                                      projectiles, Bless, Day of the Gods and Mass Curse, plus Wizard Eye and
 *                                      Armageddon, which the original event cast leaves undone.
 */
inline bool isVerifiedEventSpell(SpellId spell) {
    const int id = static_cast<int>(spell);
    return isEventProjectileSpell(spell) || id == 12 || id == 46 || id == 83 || id == 91 || id == 98;
}

/**
 * Refuses an MM6 spell whose target and effect are not verified for the given source, before anything changes.
 * Player bow and blaster projectiles are not spells and keep their queue behavior.
 *
 * @param title                         Running game title, everything passes outside MM6.
 * @param spell                         Spell about to take effect.
 * @param source                        Where the cast comes from.
 */
inline void requireVerifiedSpellEffect(GameTitle title, SpellId spell, SpellEffectSource source) {
    if (title != GameTitle::MM6)
        return;
    if (source == SpellEffectSource::PlayerQueue &&
        (spell == SPELL_NONE || spell == SPELL_BOW_ARROW || spell == SPELL_BLASTER_PROJECTILE))
        return;
    if (source == SpellEffectSource::PlayerQueue && isVerifiedPlayerSpell(spell))
        return;
    if (source == SpellEffectSource::Monster && isVerifiedMonsterSpell(spell))
        return;
    if (source == SpellEffectSource::Event && isVerifiedEventSpell(spell))
        return;
    if (source == SpellEffectSource::Damage && isPlayerDamageSpell(spell))
        return;
    throw std::runtime_error("MM6 spell target and effect dispatch are not implemented");
}

/**
 * Refuses an MM6 player cast that uses a fixed skill instead of the caster's own, as scrolls, NPCs and temples do.
 * Only the spellbook cost and recovery rule is verified.
 *
 * @param spell                         Spell being queued.
 * @param hasSkillOverride              Whether the cast supplies its own skill.
 */
inline void requireVerifiedPlayerCastSkill(SpellId spell, bool hasSkillOverride) {
    if (hasSkillOverride && isRegularSpell(spell))
        throw std::runtime_error("MM6 scroll, NPC and temple casts lack a verified cost and recovery rule");
}

/**
 * @param spell                         Spell the player picked in the spellbook or set as the quick spell.
 * @return                              Whether the MM6 interface should turn the cast down instead of queueing it.
 */
inline bool shouldRefusePlayerSpell(SpellId spell) {
    return isRegularSpell(spell) && !isVerifiedPlayerSpell(spell);
}

}  // namespace mm6
