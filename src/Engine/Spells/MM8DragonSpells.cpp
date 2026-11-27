#include "Engine/Spells/MM8DragonSpells.h"

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "Media/Audio/AudioPlayer.h"

namespace mm8 {

/**
 * Launches a spell projectile from a third of the party's height, as MM8's projectile spells do.
 *
 * @param cast                          Queued cast.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @param mastery                       Caster's mastery in the spell's skill.
 * @param sprite                        Spell sprite with the spell's object set.
 * @param target                        Monster the spell aims at, or none.
 * @param direction                     Direction toward the target, or the party's view when there is none.
 * @offset 0x42750E
 */
static void launchProjectile(CastSpellInfo *cast, int spellLevel, Mastery mastery, SpriteObject &sprite, Pid target,
                             const AIDirection &direction) {
    sprite.containing_item.Reset();
    sprite.spell_level = spellLevel;
    sprite.uSpellID = cast->uSpellID;
    sprite.spell_skill = mastery;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.spell_caster_pid = Pid(OBJECT_Character, cast->casterCharacterIndex);
    sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 3);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = target;
    sprite.field_60_distance_related_prolly_lod = direction.uDistance;
    sprite.uFacing = direction.uYawAngle;
    if (pParty->bTurnBasedModeOn)
        sprite.uAttributes |= SPRITE_HALT_TURN_BASED;
    const int speed = pObjectTable->pObjects[sprite.uObjectDescID].uSpeed;
    if (sprite.Create(direction.uYawAngle, direction.uPitchAngle, speed, cast->casterCharacterIndex + 1) != -1 && pParty->bTurnBasedModeOn)
        ++pTurnEngine->pending_actions;
}

CastResult castFlameBlast(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite,
                          Pid target, const AIDirection &direction) {
    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);
    launchProjectile(cast, spellLevel, mastery, sprite, target, direction);
    return CAST_RESULT_SUCCEEDED;
}

int flameBlastDamage(int spellLevel, Mastery mastery) {
    switch (mastery) {
    case MASTERY_NOVICE:
    case MASTERY_EXPERT:
        return 10 + grng->randomDice(spellLevel, 10);
    case MASTERY_MASTER:
        return 11 + grng->randomDice(spellLevel, 11);
    case MASTERY_GRANDMASTER:
        return 12 + grng->randomDice(spellLevel, 12);
    default:
        return 0;
    }
}

bool isFlameBlastProjectile(int spriteIndex) {
    return pSpriteObjects[spriteIndex].spriteId == spriteForSpell(SPELL_DRAGON_FLAME_BLAST);
}

void explodeFlameBlast(int spriteIndex) {
    SpriteObject &object = pSpriteObjects[spriteIndex];
    const ObjectData &projectile = pObjectTable->pObjects[object.uObjectDescID];
    object.spriteId = impactSprite(object.spriteId);
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    if (object.uObjectDescID == 0)
        SpriteObject::Remove(spriteIndex);
    object.spellSpriteStop();
    pushAoeAttack(Pid(OBJECT_Sprite, spriteIndex), engine->config->gameplay.AoeDamageDistance.value(), object.vPosition,
                  object.spellCasterAbility);
    if (projectile.uFlags & OBJECT_DESC_TRAIL_PARTICLE)
        trail_particle_generator.GenerateTrailParticles(object.vPosition.x, object.vPosition.y, object.vPosition.z,
                                                        projectile.uParticleTrailColor);
    pAudioPlayer->playSpellSound(object.uSpellID, true, SOUND_MODE_PID, Pid(OBJECT_Sprite, spriteIndex));
}

} // namespace mm8
