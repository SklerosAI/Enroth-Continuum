#include "Engine/Spells/MM8RacialSpells.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM6/MM6ChestTrap.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Random/Random.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "Media/Audio/AudioPlayer.h"

namespace mm8 {

static constexpr SoundId SOUND_CHARM_IMPACT = static_cast<SoundId>(15041);

static Time expiryIn(int64_t seconds) {
    return pParty->GetPlayingTime() + spellDuration(seconds);
}

static void launchProjectile(CastSpellInfo *cast, int spellLevel, Mastery mastery, SpriteObject &sprite, Pid target,
                             const AIDirection &direction) {
    sprite.containing_item.Reset();
    sprite.spell_level = spellLevel;
    sprite.uSpellID = cast->uSpellID;
    sprite.spell_skill = mastery;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.spell_caster_pid = worldCharacterSource(pParty->pCharacters, cast->casterCharacterIndex);
    sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 3);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = target;
    sprite.field_60_distance_related_prolly_lod = direction.uDistance;
    sprite.uFacing = direction.uYawAngle;
    if (pParty->bTurnBasedModeOn)
        sprite.uAttributes |= SPRITE_HALT_TURN_BASED;
    int speed = pObjectTable->pObjects[sprite.uObjectDescID].uSpeed;
    if (sprite.Create(direction.uYawAngle, direction.uPitchAngle, speed, cast->casterCharacterIndex + 1) != -1 && pParty->bTurnBasedModeOn)
        ++pTurnEngine->pending_actions;
}

static int64_t glamourSeconds(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_NOVICE:
    case MASTERY_EXPERT:
        return 300 * spellLevel;
    case MASTERY_MASTER:
        return 3600 * spellLevel;
    case MASTERY_GRANDMASTER:
        return 7200 * spellLevel;
    default:
        return 0;
    }
}

static int64_t travelersBoonSeconds(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_EXPERT:
        return 1800 * spellLevel;
    case MASTERY_MASTER:
        return 3600 * spellLevel;
    case MASTERY_GRANDMASTER:
        return 7200 * spellLevel;
    default:
        return 0;
    }
}

static int64_t levitateSeconds(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_EXPERT:
        return 600 * spellLevel;
    case MASTERY_MASTER:
        return 3600 * spellLevel;
    case MASTERY_GRANDMASTER:
        return 10800 * spellLevel;
    default:
        return 0;
    }
}

static int64_t blindSeconds(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_NOVICE:
    case MASTERY_EXPERT:
    case MASTERY_MASTER:
        return 300 * spellLevel;
    case MASTERY_GRANDMASTER:
        return 600 * spellLevel;
    default:
        return 0;
    }
}

static int64_t charmSeconds(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_NOVICE:
    case MASTERY_EXPERT:
        return 600 * spellLevel;
    case MASTERY_MASTER:
        return 3600 * spellLevel;
    case MASTERY_GRANDMASTER:
        return 29030400;
    default:
        return 0;
    }
}

static void endProjectile(int spriteIndex) {
    SpriteObject &object = pSpriteObjects[spriteIndex];
    object.spriteId = impactSprite(object.spriteId);
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    if (object.uObjectDescID == 0)
        SpriteObject::Remove(spriteIndex);
    object.spellSpriteStop();
}

CastResult castDarkElfVampireSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana,
                                   SpriteObject &sprite, Pid target, const AIDirection &direction) {
    Character &caster = pParty->pCharacters[cast->casterCharacterIndex];
    caster.SpendMana(mana);

    switch (cast->uSpellID) {
    case SPELL_DARK_ELF_GLAMOUR:
        applyPersonalBuff(&caster.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR], expiryIn(glamourSeconds(mastery, spellLevel)), mastery, (spellLevel + 5) / 2);
        return CAST_RESULT_SUCCEEDED;
    case SPELL_DARK_ELF_TRAVELERS_BOON: {
        const Time expiry = expiryIn(travelersBoonSeconds(mastery, spellLevel));
        EngineIocContainer::ResolveSpellFxRenderer()->SetPartyBuffAnim(SPELL_AIR_FEATHER_FALL);
        const int source = partyBuffCasterFromActiveSlot(pParty->pCharacters, cast->casterCharacterIndex) + 1;
        pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Apply(expiry, MASTERY_EXPERT, 0, source, -1);
        pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Apply(expiry, MASTERY_EXPERT, 3, source, -1);
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(expiry, MASTERY_EXPERT, 0, source, -1);
        return CAST_RESULT_SUCCEEDED;
    }
    case SPELL_DARK_ELF_BLIND:
    case SPELL_DARK_ELF_DARKFIRE_BOLT:
    case SPELL_VAMPIRE_LIFEDRAIN:
    case SPELL_VAMPIRE_CHARM:
        launchProjectile(cast, spellLevel, mastery, sprite, target, direction);
        return CAST_RESULT_SUCCEEDED;
    case SPELL_VAMPIRE_LEVITATE:
        applyPersonalBuff(&caster.mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE], expiryIn(levitateSeconds(mastery, spellLevel)), mastery, 0);
        return CAST_RESULT_SUCCEEDED;
    case SPELL_VAMPIRE_MISTFORM:
        applyPersonalBuff(&caster.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM], expiryIn(600 * spellLevel), mastery, 0);
        return CAST_RESULT_SUCCEEDED;
    default:
        assert(false);
        return CAST_RESULT_NOT_IMPLEMENTED;
    }
}

Duration spellDuration(int64_t seconds) {
    static constexpr double kOneThirtieth = 1.0f / 30; // MM8-Rel.exe 0x4EA480 is a float.
    return Duration::fromTicks(static_cast<int64_t>(static_cast<double>(seconds * 128) * kOneThirtieth));
}

bool blindImpact(int spriteIndex, Pid pid) {
    SpriteObject &object = pSpriteObjects[spriteIndex];
    if (pid.type() == OBJECT_Actor) {
        Actor &actor = pActors[pid.id()];
        if (actor.DoesDmgTypeDoDamage(DAMAGE_MIND)) {
            const Time expiry = expiryIn(blindSeconds(object.spell_skill, object.spell_level));
            actor.mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Apply(expiry, object.spell_skill, 0, 0, -1);
            actor.mm8Buffs[ACTOR_BUFF_MM8_WANDER].Apply(expiry, object.spell_skill, 0, 0, -1);
            actor.attributes |= ACTOR_AGGRESSOR;
            EngineIocContainer::ResolveSpellFxRenderer()->sparklesOnActorAfterItCastsBuff(&actor, Color());
        }
    }
    SpriteObject::Remove(spriteIndex);
    return false;
}

bool damageBoltImpact(int spriteIndex, Pid pid) {
    applySpellSpriteDamage(spriteIndex, pid);
    endProjectile(spriteIndex);
    pAudioPlayer->playSpellSound(pSpriteObjects[spriteIndex].uSpellID, true, SOUND_MODE_PID, Pid(OBJECT_Sprite, spriteIndex));
    return false;
}

bool charmImpact(int spriteIndex, Pid pid) {
    SpriteObject &object = pSpriteObjects[spriteIndex];
    if (pid.type() == OBJECT_Actor) {
        const Time expiry = expiryIn(charmSeconds(object.spell_skill, object.spell_level));
        const Vec3i center = pActors[pid.id()].pos.toInt();
        int charmed = 0;
        for (Actor &actor : pActors) {
            if (charmed == 99)
                break; // MM8-Rel.exe 0x46A4B6 is given room for 100 and stops at 99.
            const Vec3i delta = actor.pos.toInt() - center;
            const int distance = mm6::approximateLength(std::abs(delta.x), std::abs(delta.y), std::abs(delta.z));
            if (distance > 256 || actor.aiState == Dying || actor.aiState == Dead || actor.aiState == Removed ||
                actor.aiState == Disabled || actor.aiState == Summoned)
                continue;
            charmed++;
            if (!actor.DoesDmgTypeDoDamage(DAMAGE_MIND))
                continue;
            actor.buffs[ACTOR_BUFF_BERSERK].Reset();
            actor.buffs[ACTOR_BUFF_ENSLAVED].Reset();
            actor.buffs[ACTOR_BUFF_CHARM].Apply(expiry, object.spell_skill, 0, 0, -1);
            EngineIocContainer::ResolveSpellFxRenderer()->sparklesOnActorAfterItCastsBuff(&actor, Color());
        }
    }
    endProjectile(spriteIndex);
    pAudioPlayer->playSound(SOUND_CHARM_IMPACT, SOUND_MODE_PID, Pid(OBJECT_Sprite, spriteIndex));
    return false;
}

DamageType darkfireDamageType(const MonsterInfo &monster) {
    return monster.resFire < monster.resDark ? DAMAGE_FIRE : DAMAGE_DARK;
}

int lifedrainDamage(int spellLevel, Mastery mastery) {
    switch (mastery) {
    case MASTERY_NOVICE:
    case MASTERY_EXPERT:
        return grng->randomDice(spellLevel, 3) + 3;
    case MASTERY_MASTER:
        return grng->randomDice(spellLevel, 5) + 5;
    case MASTERY_GRANDMASTER:
        return grng->randomDice(spellLevel, 7) + 7;
    default:
        return 0;
    }
}

void lifedrainHeal(Character &caster, int monsterHp, int damage) {
    int heal = std::min(monsterHp / 3, damage / 3);
    if (damage != 0 && heal == 0)
        heal = 1;
    caster.health += heal;
    if (caster.health > caster.GetMaxHealth())
        caster.health = caster.GetMaxHealth();
}

bool partyLevitates() {
    for (const Character &character : pParty->pCharacters)
        if (character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE].Active())
            return true;
    return false;
}

} // namespace mm8
