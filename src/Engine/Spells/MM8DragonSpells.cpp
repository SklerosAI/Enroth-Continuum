#include "Engine/Spells/MM8DragonSpells.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Random/Random.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/UI/UIStatusBar.h"

#include "Library/Color/ColorTable.h"

#include "Utility/Math/TrigLut.h"

#include "Media/Audio/AudioPlayer.h"

namespace mm8 {

/**
 * Shows why a cast can't go ahead, with the fail sound. MM8 still sets the spell's whole recovery.
 *
 * @param reason                        Status text.
 * @offset 0x42945B
 */
static void refuseCast(LstrId reason) {
    engine->_statusBar->setEvent(reason);
    pAudioPlayer->playUISound(spellFailSound());
}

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
    sprite.spell_caster_pid = worldCharacterSource(pParty->pCharacters, cast->casterCharacterIndex);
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

/**
 * @param id                            MM8 monster id.
 * @return                              Whether MM8 counts the monster as undead, its monster supertype 1.
 * @offset 0x437174
 */
static bool isUndead(MonsterId id) {
    const int value = std::to_underlying(id);
    return (value >= 49 && value <= 54) || (value >= 163 && value <= 165) || (value >= 172 && value <= 174);
}

/**
 * @param id                            MM8 monster id.
 * @return                              Whether the monster is a malevolent boulder, MM8's monster supertype 4.
 * @offset 0x4370AB
 */
static bool isMalevolentBoulder(MonsterId id) {
    const int value = std::to_underlying(id);
    return value >= 142 && value <= 144;
}

/**
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @return                              How long Fear frightens a monster.
 */
static Duration fearDuration(int spellLevel, Mastery mastery) {
    return Duration::fromMinutes((mastery == MASTERY_NOVICE ? 3 : 5) * spellLevel);
}

/**
 * Frightens a monster that fails its Mind resistance roll, and makes it an aggressor.
 *
 * @param actor                         Monster to frighten.
 * @param spellLevel                    Caster's Dragon ability level.
 * @param mastery                       Caster's Dragon ability mastery.
 * @return                              Whether the monster was frightened.
 */
static bool frighten(Actor &actor, int spellLevel, Mastery mastery) {
    if (!actor.DoesDmgTypeDoDamage(DAMAGE_MIND))
        return false;
    actor.buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + fearDuration(spellLevel, mastery), mastery, 0, 0, -1);
    actor.attributes |= ACTOR_AGGRESSOR;
    return true;
}

/**
 * @return                              Monsters within an octagonal distance of 512 of the party that aren't dying,
 *                                      dead, removed, summoned or disabled, at most 99 of them.
 * @offset 0x46A4B6
 */
static std::vector<Actor *> actorsAroundParty() {
    std::vector<Actor *> result;
    for (Actor &actor : pActors) {
        if ((actor.pos.toInt() - pParty->pos.toInt()).octagonalLength() > 512)
            continue;
        if (actor.aiState == Dead || actor.aiState == Dying || actor.aiState == Removed || actor.aiState == Disabled ||
            actor.aiState == Summoned)
            continue;
        result.push_back(&actor);
        if (result.size() == 99)
            break;
    }
    return result;
}

/**
 * Places a wisp at a random point near the party. Indoors a point off the party's sector or too far from the floor
 * leaves no wisp.
 *
 * @param casterIndex                   Party index of the caster, who owns the wisp.
 * @param mastery                       Caster's Light Magic mastery, which picks the wisp.
 * @param duration                      How long the wisp stays.
 * @offset 0x44E4E6
 */
static void spawnWisp(int casterIndex, Mastery mastery, Duration duration) {
    std::string_view name = "Will ' O Wisp A";
    if (mastery == MASTERY_GRANDMASTER)
        name = "Will ' O Wisp C";
    else if (mastery == MASTERY_MASTER)
        name = "Will ' O Wisp B";
    const MonsterId id = pMonsterList->GetMonsterIDByName(name);

    Actor *actor = AllocateActor();
    if (!actor)
        return;

    const int partySectorId = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pBLVRenderParams->uPartySectorID : 0;
    const int radius = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR ? 128 : 64;
    const int angle = grng->random(2048);

    actor->hp = pMonsterStats->infos[id].hp;
    actor->monsterInfo = pMonsterStats->infos[id];
    actor->monsterId = id;
    actor->radius = pMonsterList->monsters[id].monsterRadius;
    actor->height = pMonsterList->monsters[id].monsterHeight;
    actor->monsterInfo.goldDiceRolls = 0;
    actor->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    actor->monsterInfo.exp = 0;
    actor->moveSpeed = pMonsterList->monsters[id].movementSpeed;
    actor->initialPosition = pParty->pos + Vec3f(TrigLUT.cos(angle) * radius, TrigLUT.sin(angle) * radius, 0);
    actor->pos = actor->initialPosition;
    actor->tetherDistance = 256;
    actor->sectorId = partySectorId;
    actor->PrepareSprites(0);
    actor->monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
    actor->hostilityGroup = MONSTER_TYPE_INVALID;
    actor->group = 0;
    actor->currentActionTime = 0_ticks;
    actor->aiState = Summoned;
    actor->currentActionLength = 256_ticks;
    actor->UpdateAnimation();

    bool positionValid = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR;
    if (!positionValid && pIndoor->GetSector(actor->pos) == partySectorId) {
        const float floor = BLV_GetFloorLevel(actor->pos, partySectorId);
        positionValid = floor != -30000 && std::abs(floor - pParty->pos.z) <= 1024;
    }
    if (!positionValid) {
        actor->Remove();
        return;
    }
    actor->summonerId = worldCharacterSource(pParty->pCharacters, casterIndex);
    actor->buffs[ACTOR_BUFF_SUMMONED].Apply(pParty->GetPlayingTime() + duration, mastery, actor->summonerId.id(), 0, -1);
}

CastResult castSummonWisp(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana) {
    Duration duration = Duration::fromMinutes(5 * spellLevel);
    int limit = 1;
    if (mastery == MASTERY_MASTER || mastery == MASTERY_GRANDMASTER) {
        duration = Duration::fromMinutes(15 * spellLevel);
        limit = mastery == MASTERY_MASTER ? 3 : 5;
    }

    const Pid summoner = worldCharacterSource(pParty->pCharacters, cast->casterCharacterIndex);
    const int summoned = std::ranges::count_if(pActors, [&](const Actor &actor) {
        return actor.aiState != Dead && actor.aiState != Removed && actor.aiState != Disabled && actor.summonerId == summoner;
    });
    if (summoned >= limit) {
        refuseCast(LSTR_THIS_CHARACTER_CANT_SUMMON_ANY_MORE);
        return CAST_RESULT_REFUSED;
    }

    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);
    spawnWisp(cast->casterCharacterIndex, mastery, duration);
    return CAST_RESULT_SUCCEEDED;
}

CastResult castDarkGrasp(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite,
                         Pid target, const AIDirection &direction) {
    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);
    launchProjectile(cast, spellLevel, mastery, sprite, target, direction);
    return CAST_RESULT_SUCCEEDED;
}

/**
 * @param depth                         View depth to look within.
 * @return                              Monsters drawn within `depth` that the view ray reaches, dying and dead ones
 *                                      included, without removed, summoned or disabled ones, at most 99 of them.
 * @offset 0x46A269
 */
static std::vector<Actor *> actorsInViewWithBodies(int depth) {
    std::vector<Actor *> result;
    for (int i = 0; i < render->uNumBillboardsToDraw && result.size() < 99; i++) {
        const int billboardId = render->pSortedBillboardRenderListD3D[i]->sParentBillboardID;
        if (billboardId == -1)
            continue;
        const RenderBillboard &billboard = pBillboardRenderList[billboardId];
        if (billboard.object_pid.type() != OBJECT_Actor || billboard.view_space_z > depth)
            continue;
        Actor &actor = pActors[billboard.object_pid.id()];
        if (actor.aiState == Removed || actor.aiState == Summoned || actor.aiState == Disabled)
            continue;
        if (engine->vis->DoesRayIntersectBillboard(static_cast<float>(depth), i))
            result.push_back(&actor);
    }
    return result;
}

/**
 * @param depth                         View depth to look within.
 * @return                              Indices of the sprite objects drawn within `depth`, at most 99 of them.
 * @offset 0x46A440
 */
static std::vector<int> spriteObjectsInView(int depth) {
    std::vector<int> result;
    for (int i = 0; i < render->uNumBillboardsToDraw && result.size() < 99; i++) {
        const int billboardId = render->pSortedBillboardRenderListD3D[i]->sParentBillboardID;
        if (billboardId == -1)
            continue;
        const RenderBillboard &billboard = pBillboardRenderList[billboardId];
        if (billboard.object_pid.type() == OBJECT_Sprite && billboard.view_space_z <= depth)
            result.push_back(billboard.object_pid.id());
    }
    return result;
}

/**
 * @param offset                        Where the pushed thing is, relative to the party for monsters.
 * @return                              The offset scaled to a length of about 100, rounded down per axis as MM8's
 *                                      fixed point does.
 * @offset 0x43917B
 */
static Vec3i scaledTo100(Vec3i offset) {
    const int64_t lengthSqr = static_cast<int64_t>(offset.x) * offset.x + static_cast<int64_t>(offset.y) * offset.y +
                              static_cast<int64_t>(offset.z) * offset.z;
    int root = static_cast<int>(std::sqrt(static_cast<double>(lengthSqr)));
    // MM8-Rel.exe 0x4516C1 adjusts the integer root before the normalization helper makes its divisor odd.
    if (lengthSqr > 1 && lengthSqr - static_cast<int64_t>(root) * root >= root - 1)
        ++root;
    const int inverse = 65536 / (root | 1);
    auto scale = [inverse](int value) { return static_cast<int>((static_cast<int64_t>(value) * inverse * 100) >> 16); };
    return Vec3i(scale(offset.x), scale(offset.y), scale(offset.z));
}

CastResult castFlameBlast(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite,
                          Pid target, const AIDirection &direction) {
    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);
    launchProjectile(cast, spellLevel, mastery, sprite, target, direction);
    return CAST_RESULT_SUCCEEDED;
}

CastResult castFlight(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana) {
    Character &caster = pParty->pCharacters[cast->casterCharacterIndex];
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        refuseCast(LSTR_CAN_NOT_CAST_FLY_INDOORS);
        return CAST_RESULT_FAILED;
    }
    if (!caster.GetMaxMana() && !engine->config->debug.AllMagic.value()) {
        refuseCast(LSTR_SPELL_FAILED);
        return CAST_RESULT_FAILED;
    }
    if (!caster.CanCastSpell(mana)) {
        pAudioPlayer->playUISound(spellFailSound()); // MM8-Rel.exe 0x42637D.
        return CAST_RESULT_FAILED;
    }
    caster.SpendMana(mana);
    const bool drainsNothing = mastery == MASTERY_GRANDMASTER;
    SpellBuff &fly = pParty->pPartyBuffs[PARTY_BUFF_FLY];
    fly.Apply(pParty->GetPlayingTime() + Duration::fromHours(spellLevel), mastery, drainsNothing ? 0 : 1, 0,
              partyBuffCasterFromActiveSlot(pParty->pCharacters, cast->casterCharacterIndex));
    return CAST_RESULT_SUCCEEDED;
}

CastResult castFear(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                    const AIDirection &direction) {
    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);
    if (mastery < MASTERY_MASTER) {
        launchProjectile(cast, spellLevel, mastery, sprite, target, direction);
        return CAST_RESULT_SUCCEEDED;
    }

    const std::vector<Actor *> actors = mastery == MASTERY_MASTER ? actorsAroundParty() :
                                        render->getActorsInViewport(engine->config->gameplay.MassSpellDepth.value());
    EngineIocContainer::ResolveSpellFxRenderer()->FadeScreen__like_Turn_Undead_and_mb_Armageddon(colorTable.Night, 192_ticks);
    SpriteObject burst = sprite;
    burst.containing_item.Reset();
    burst.spriteId = impactSprite(sprite.spriteId);
    burst.uObjectDescID = pObjectTable->ObjectIDByItemID(burst.spriteId);
    burst.spell_level = spellLevel;
    burst.uSpellID = cast->uSpellID;
    burst.spell_skill = mastery;
    burst.spell_caster_pid = worldCharacterSource(pParty->pCharacters, cast->casterCharacterIndex);
    for (Actor *actor : actors) {
        if (isUndead(actor->monsterInfo.id))
            break; // MM8 ends the whole cast at the first undead monster.
        burst.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8f);
        burst.spell_target_pid = Pid(OBJECT_Actor, actor->id);
        burst.Create(0, 0, 0, 0);
        frighten(*actor, spellLevel, mastery);
    }
    return CAST_RESULT_SUCCEEDED;
}

CastResult castWingBuffet(CastSpellInfo *cast, int mana) {
    pParty->pCharacters[cast->casterCharacterIndex].SpendMana(mana);

    // MM8 checks the line of sight from each pushed thing to the previous one's scaled push, and to stack garbage for
    // the first one. That first point is zero here.
    Vec3i sightTarget;
    for (Actor *actor : actorsInViewWithBodies(2048)) {
        if (isMalevolentBoulder(actor->monsterInfo.id))
            continue;
        if (actor->aiState == AttackingMelee || actor->aiState == AttackingRanged1 || actor->aiState == AttackingRanged2 ||
            actor->aiState == AttackingRanged3 || actor->aiState == AttackingRanged4)
            continue;
        if (actor->aiState != Dying && actor->aiState != Dead)
            Actor::AI_Pain(actor->id, Pid(), 1);
        if (!Check_LineOfSight(actor->pos + Vec3f(0, 0, 50), sightTarget.toFloat()))
            continue;
        sightTarget = scaledTo100(actor->pos.toInt() - pParty->pos.toInt());
        actor->velocity = (sightTarget * 50).toFloat();
    }

    for (int spriteIndex : spriteObjectsInView(2048)) {
        SpriteObject &object = pSpriteObjects[spriteIndex];
        if (!Check_LineOfSight(object.vPosition + Vec3f(0, 0, 50), sightTarget.toFloat()))
            continue;
        const Vec3i position = object.vPosition.toInt();
        const Vec3i party = pParty->pos.toInt();
        sightTarget = scaledTo100(Vec3i(position.x - party.x, position.y - party.y, position.z)); // MM8 leaves the party's height in.
        object.vVelocity = (sightTarget * 50).toFloat();
    }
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

bool isFearProjectile(int spriteIndex) {
    return pSpriteObjects[spriteIndex].spriteId == spriteForSpell(SPELL_DRAGON_FEAR);
}

void fearImpact(int spriteIndex, Pid target) {
    const SpriteObject &object = pSpriteObjects[spriteIndex];
    if (target.type() == OBJECT_Actor && frighten(pActors[target.id()], object.spell_level, object.spell_skill))
        EngineIocContainer::ResolveSpellFxRenderer()->sparklesOnActorAfterItCastsBuff(&pActors[target.id()], Color());
    SpriteObject::Remove(spriteIndex);
}

bool isDarkGraspProjectile(int spriteIndex) {
    return pSpriteObjects[spriteIndex].spriteId == spriteForSpell(SPELL_DARK_DARK_GRASP);
}

void darkGraspImpact(int spriteIndex, Pid target) {
    const SpriteObject &object = pSpriteObjects[spriteIndex];
    if (target.type() == OBJECT_Actor && pActors[target.id()].DoesDmgTypeDoDamage(DAMAGE_DARK)) {
        Actor &actor = pActors[target.id()];
        const Mastery mastery = object.spell_skill;
        const Time expiry = pParty->GetPlayingTime() + Duration::fromMinutes((mastery == MASTERY_GRANDMASTER ? 10 : 5) * object.spell_level);
        actor.buffs[ACTOR_BUFF_SLOWED].Apply(expiry, mastery, 4, 0, -1);
        actor.buffs[ACTOR_BUFF_HALVED_ARMOR].Apply(expiry, mastery, 0, 0, -1);
        actor.mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Apply(expiry, mastery, 0, 0, -1);
        actor.mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED].Apply(expiry, mastery, 0, 0, -1);
        actor.attributes |= ACTOR_AGGRESSOR;
        EngineIocContainer::ResolveSpellFxRenderer()->sparklesOnActorAfterItCastsBuff(&actor, Color());
    }
    SpriteObject::Remove(spriteIndex);
}

bool attacksAsDragon(const Character &character) {
    return characterClassForm(character).rules.primaryAttack == ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED;
}

void queueDragonRangedAttack() {
    pushSpellOrRangedAttack(SPELL_DRAGON_RANGED_ATTACK, pParty->activeCharacterIndex(), CombinedSkillValue::none(), 0);
    pParty->activeCharacter().playReaction(SPEECH_CAST_SPELL);
    pAudioPlayer->playUISound(soundForSpell(SPELL_DRAGON_RANGED_ATTACK));
}

void launchDragonRangedAttack(CastSpellInfo *cast, int spellLevel, Mastery mastery, SpriteObject &sprite, Pid target,
                              const AIDirection &direction) {
    sprite.containing_item.Reset(); // MM8 copies the main hand, which a Dragon can't fill.
    sprite.spell_level = spellLevel;
    sprite.uSpellID = cast->uSpellID;
    sprite.spell_skill = mastery;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.spell_caster_pid = worldCharacterSource(pParty->pCharacters, cast->casterCharacterIndex);
    sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 2);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = target;
    sprite.field_60_distance_related_prolly_lod = direction.uDistance;
    sprite.uFacing = direction.uYawAngle;
    sprite.uAttributes |= SPRITE_MISSILE;
    if (pParty->bTurnBasedModeOn)
        sprite.uAttributes |= SPRITE_HALT_TURN_BASED;
    const int speed = pObjectTable->pObjects[sprite.uObjectDescID].uSpeed;
    if (sprite.Create(direction.uYawAngle, direction.uPitchAngle, speed, cast->casterCharacterIndex + 1) != -1 && pParty->bTurnBasedModeOn)
        ++pTurnEngine->pending_actions;
}

int dragonRangedAttackDamage(int spellLevel) {
    return 10 + grng->randomDice(spellLevel, 10);
}

bool isDragonRangedAttackProjectile(int spriteIndex) {
    const SpriteObject &object = pSpriteObjects[spriteIndex];
    return object.uSpellID == SPELL_DRAGON_RANGED_ATTACK && object.spriteId == spriteForSpell(SPELL_DRAGON_RANGED_ATTACK);
}

void dragonRangedAttackImpact(int spriteIndex, Pid target) {
    applySpellSpriteDamage(spriteIndex, target);
    SpriteObject &object = pSpriteObjects[spriteIndex]; // A kill can drop an item, which may reallocate pSpriteObjects.
    object.spriteId = impactSprite(object.spriteId);
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    if (object.uObjectDescID == 0)
        SpriteObject::Remove(spriteIndex);
    object.spellSpriteStop();
}

} // namespace mm8
