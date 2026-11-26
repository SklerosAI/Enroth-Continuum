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
 * A player cast passes for every regular spell and for bow and blaster projectiles.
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
    if (source == SpellEffectSource::PlayerQueue && isRegularSpell(spell))
        return;
    if (source == SpellEffectSource::Monster && isVerifiedMonsterSpell(spell))
        return;
    if (source == SpellEffectSource::Event && isVerifiedEventSpell(spell))
        return;
    if (source == SpellEffectSource::Damage && isPlayerDamageSpell(spell))
        return;
    throw std::runtime_error("MM6 spell target and effect dispatch are not implemented");
}

}  // namespace mm6
