#include "Engine/Spells/MM8SharedSpells2.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"
#include "Utility/String/Format.h"

namespace mm8 {

static constexpr size_t SPIRIT_LASH_MAX_TARGETS = 99;

static void initSprite(SpriteObject &sprite, int spellLevel, Mastery mastery, const CastSpellInfo &cast) {
    sprite.containing_item.Reset();
    sprite.spell_level = spellLevel;
    sprite.uSpellID = cast.uSpellID;
    sprite.spell_skill = mastery;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.spell_caster_pid = worldCharacterSource(pParty->pCharacters, cast.casterCharacterIndex);
}

static void useNextSprite(SpriteObject &sprite) {
    sprite.spriteId = static_cast<SpriteId>(std::to_underlying(sprite.spriteId) + 1);
}

/**
 * Puts the sprite of a single target spell on the monster, as MM8's cases do.
 *
 * @param sprite                        Initialized spell sprite.
 * @param cast                          Queued cast.
 * @param actor                         Monster.
 * @param z                             Height to put the sprite at.
 * @param direction                     Direction toward the monster.
 */
static void attachSprite(SpriteObject &sprite, const CastSpellInfo &cast, const Actor &actor, float z, const AIDirection &direction) {
    sprite.vPosition = Vec3f(actor.pos.x, actor.pos.y, z);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = Pid(OBJECT_Actor, actor.id);
    sprite.field_60_distance_related_prolly_lod = direction.uDistance;
    sprite.uFacing = direction.uYawAngle;
    sprite.uAttributes |= SPRITE_ATTACHED_TO_HEAD;
    sprite.Create(0, 0, 0, cast.casterCharacterIndex + 1);
}

/**
 * @param a                             One point.
 * @param b                             The other point.
 * @return                              MM8's integer estimate of the distance between them.
 * @offset 0x46A4B6
 */
static int approximateDistance(const Vec3f &a, const Vec3f &b) {
    std::array<int, 3> d = {std::abs(static_cast<int>(a.x - b.x)), std::abs(static_cast<int>(a.y - b.y)), std::abs(static_cast<int>(a.z - b.z))};
    std::ranges::sort(d, std::greater());
    return d[0] + (11 * d[1] >> 5) + (d[2] >> 2);
}

static bool isFoundByRadiusSearch(const Actor &actor) {
    return actor.aiState != Dying && actor.aiState != Dead && actor.aiState != Removed && actor.aiState != Summoned && actor.aiState != Disabled;
}

static CastResult castSpiritLash(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite) {
    spendMana(*cast, mana);
    initSprite(sprite, spellLevel, mastery, *cast);
    const int radius = mastery == MASTERY_GRANDMASTER ? 512 : 256;
    std::vector<int> targets;
    for (const Actor &actor : pActors)
        if (targets.size() < SPIRIT_LASH_MAX_TARGETS && approximateDistance(actor.pos, pParty->pos) <= radius && isFoundByRadiusSearch(actor))
            targets.push_back(actor.id);
    for (int id : targets) {
        sprite.vPosition = pActors[id].pos;
        sprite.spell_target_pid = Pid(OBJECT_Actor, id);
        Actor::DamageMonsterFromParty(Pid(OBJECT_Sprite, sprite.Create(0, 0, 0, 0)), id, Vec3f());
    }
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castTurnUndead(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite) {
    const Duration duration = mastery >= MASTERY_MASTER ? Duration::fromMinutes(3 + 5 * spellLevel) : Duration::fromMinutes(3 + spellLevel);
    spendMana(*cast, mana);
    useNextSprite(sprite);
    initSprite(sprite, spellLevel, mastery, *cast);
    for (Actor *actor : render->getActorsInViewport(engine->config->gameplay.MassSpellDepth.value())) {
        if (!isUndeadMonster(actor->monsterInfo.id))
            continue;
        sprite.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8f);
        sprite.spell_target_pid = Pid(OBJECT_Actor, actor->id);
        sprite.Create(0, 0, 0, 0);
        actor->buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + duration, mastery, 0, 0, -1);
        actor->attributes |= ACTOR_AGGRESSOR;
    }
    EngineIocContainer::ResolveSpellFxRenderer()->FadeScreen__like_Turn_Undead_and_mb_Armageddon(colorTable.White, 192_ticks);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castTelepathy(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                                const AIDirection &direction) {
    spendMana(*cast, mana);
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_SUCCEEDED;

    Actor &actor = pActors[target.id()];
    if (!actor.ActorHasItem())
        actor.SetRandomGoldIfTheresNoItem();
    const int64_t gold = actor.items[3].isGold() ? mm8::currencyBalance(actor.items[3].goldAmount) : 0;
    Item item;
    if (actor.carriedItemId != ITEM_NULL) {
        item.itemId = actor.carriedItemId;
    } else {
        auto found = std::ranges::find_if(actor.items, [](const Item &candidate) {
            return candidate.itemId != ITEM_NULL && pItemTable->items[candidate.itemId].type != ITEM_TYPE_GOLD;
        });
        if (found != actor.items.end())
            item = *found;
    }
    if (gold > 0 && item.itemId != ITEM_NULL) {
        engine->_statusBar->setEvent(fmt::format("({}), and {} gold", item.GetDisplayName(), gold));
    } else if (gold > 0) {
        engine->_statusBar->setEvent(fmt::format("{} gold", gold));
    } else if (item.itemId != ITEM_NULL) {
        engine->_statusBar->setEvent(fmt::format("({})", item.GetDisplayName()));
    } else {
        engine->_statusBar->setEvent("nothing");
    }

    initSprite(sprite, spellLevel, mastery, *cast);
    attachSprite(sprite, *cast, actor, actor.height, direction); // MM8 puts it at the monster's height above zero, not above its feet.
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castCharm(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                            const AIDirection &direction) {
    spendMana(*cast, mana);
    const int id = target.id(); // MM8 takes the monster index from any pid, the empty one included.
    if (id >= std::ssize(pActors))
        return CAST_RESULT_SUCCEEDED;
    Actor &actor = pActors[id];
    if (!actor.DoesDmgTypeDoDamage(DAMAGE_MIND))
        return CAST_RESULT_SUCCEEDED;

    Duration duration;
    if (mastery == MASTERY_GRANDMASTER) {
        duration = Duration::fromYears(1);
    } else if (mastery == MASTERY_MASTER) {
        duration = Duration::fromMinutes(10 * spellLevel);
    } else {
        duration = Duration::fromMinutes(5 * spellLevel);
    }
    actor.buffs[ACTOR_BUFF_BERSERK].Reset();
    actor.buffs[ACTOR_BUFF_ENSLAVED].Reset();
    actor.buffs[ACTOR_BUFF_CHARM].Apply(pParty->GetPlayingTime() + duration, mastery, 0, 0, -1);
    initSprite(sprite, spellLevel, mastery, *cast);
    attachSprite(sprite, *cast, actor, actor.pos.z + actor.height, direction);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castBerserk(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                              const AIDirection &direction) {
    Duration duration;
    if (mastery == MASTERY_GRANDMASTER) {
        duration = Duration::fromHours(spellLevel);
    } else if (mastery == MASTERY_MASTER) {
        duration = Duration::fromMinutes(10 * spellLevel);
    } else {
        duration = Duration::fromMinutes(5 * spellLevel);
    }
    spendMana(*cast, mana);
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_SUCCEEDED;

    Actor &actor = pActors[target.id()];
    if (actor.DoesDmgTypeDoDamage(DAMAGE_MIND)) {
        actor.buffs[ACTOR_BUFF_CHARM].Reset();
        actor.buffs[ACTOR_BUFF_ENSLAVED].Reset();
        actor.buffs[ACTOR_BUFF_BERSERK].Apply(pParty->GetPlayingTime() + duration, mastery, 0, 0, -1);
        actor.monsterInfo.hostilityType = HOSTILITY_LONG;
    }
    initSprite(sprite, spellLevel, mastery, *cast);
    attachSprite(sprite, *cast, actor, actor.pos.z + actor.height, direction);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castEnslave(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                              const AIDirection &direction) {
    spendMana(*cast, mana);
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_SUCCEEDED;

    Actor &actor = pActors[target.id()];
    if (isUndeadMonster(actor.monsterInfo.id))
        return CAST_RESULT_FAILED;
    if (actor.DoesDmgTypeDoDamage(DAMAGE_MIND)) {
        actor.buffs[ACTOR_BUFF_BERSERK].Reset();
        actor.buffs[ACTOR_BUFF_CHARM].Reset();
        actor.buffs[ACTOR_BUFF_ENSLAVED].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(10 * spellLevel), mastery, 0, 0, -1);
    }
    initSprite(sprite, spellLevel, mastery, *cast);
    attachSprite(sprite, *cast, actor, actor.pos.z + actor.height, direction);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castMassFear(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite) {
    const Duration duration = mastery == MASTERY_GRANDMASTER ? Duration::fromMinutes(5 * spellLevel) : Duration::fromMinutes(3 * spellLevel);
    spendMana(*cast, mana);
    useNextSprite(sprite);
    initSprite(sprite, spellLevel, mastery, *cast);
    EngineIocContainer::ResolveSpellFxRenderer()->FadeScreen__like_Turn_Undead_and_mb_Armageddon(colorTable.Night, 192_ticks);
    for (Actor *actor : render->getActorsInViewport(engine->config->gameplay.MassSpellDepth.value())) {
        if (isUndeadMonster(actor->monsterInfo.id))
            break; // MM8 stops at the first undead monster in view.
        sprite.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8f);
        sprite.spell_target_pid = Pid(OBJECT_Actor, actor->id);
        sprite.Create(0, 0, 0, 0);
        if (actor->DoesDmgTypeDoDamage(DAMAGE_MIND)) {
            actor->buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + duration, mastery, 0, 0, -1);
            actor->attributes |= ACTOR_AGGRESSOR;
        }
    }
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castParalyze(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Pid target) {
    spendMana(*cast, mana);
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_SUCCEEDED;

    Actor &actor = pActors[target.id()];
    if (actor.DoesDmgTypeDoDamage(DAMAGE_LIGHT)) {
        Actor::AI_Stand(actor.id, Pid::character(0), 128_ticks, 0);
        actor.buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(3 * spellLevel), mastery, 0, 0, -1);
        actor.attributes |= ACTOR_AGGRESSOR;
        actor.velocity.x = 0;
        actor.velocity.y = 0;
        EngineIocContainer::ResolveSpellFxRenderer()->sparklesOnActorAfterItCastsBuff(&actor, Color());
    }
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castDestroyUndead(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                                    const AIDirection &direction) {
    spendMana(*cast, mana);
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_FAILED;

    Actor &actor = pActors[target.id()];
    initSprite(sprite, spellLevel, mastery, *cast);
    sprite.vPosition = Vec3f(actor.pos.x, actor.pos.y, actor.height); // MM8 puts it at the monster's height above zero.
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = target;
    sprite.field_60_distance_related_prolly_lod = direction.uDistance;
    sprite.uFacing = direction.uYawAngle;
    sprite.uAttributes |= SPRITE_ATTACHED_TO_HEAD;
    const int spriteId = sprite.Create(0, 0, 0, 0);
    if (!isUndeadMonster(actor.monsterInfo.id))
        return refuseCast(cast, LSTR_SPELL_FAILED);
    Actor::DamageMonsterFromParty(Pid(OBJECT_Sprite, spriteId), actor.id, Vec3f());
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castControlUndead(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite, Pid target,
                                    const AIDirection &direction) {
    spendMana(*cast, mana);
    Duration duration;
    if (mastery == MASTERY_GRANDMASTER) {
        duration = Duration::fromYears(1);
    } else if (mastery == MASTERY_MASTER) {
        duration = Duration::fromMinutes(5 * spellLevel);
    } else {
        duration = Duration::fromMinutes(3 * spellLevel);
    }
    if (target.type() != OBJECT_Actor)
        return CAST_RESULT_SUCCEEDED;

    Actor &actor = pActors[target.id()];
    if (!isUndeadMonster(actor.monsterInfo.id))
        return CAST_RESULT_FAILED;
    if (!actor.DoesDmgTypeDoDamage(DAMAGE_DARK))
        return refuseCast(cast, LSTR_SPELL_FAILED);
    actor.buffs[ACTOR_BUFF_BERSERK].Reset();
    actor.buffs[ACTOR_BUFF_CHARM].Reset();
    actor.buffs[ACTOR_BUFF_ENSLAVED].Apply(pParty->GetPlayingTime() + duration, mastery, 0, 0, -1);
    initSprite(sprite, spellLevel, mastery, *cast);
    attachSprite(sprite, *cast, actor, actor.pos.z + actor.height, direction);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castReanimate(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, SpriteObject &sprite) {
    int levelCap;
    switch (mastery) {
    case MASTERY_EXPERT: levelCap = 3 * spellLevel; break;
    case MASTERY_MASTER: levelCap = 4 * spellLevel; break;
    case MASTERY_GRANDMASTER: levelCap = 5 * spellLevel; break;
    default: levelCap = 2 * spellLevel; break;
    }
    spendMana(*cast, mana);
    if (!cast->targetPid)
        return CAST_RESULT_FAILED;

    const int id = cast->targetPid.id(); // MM8 takes the monster index from any pid.
    if (id >= std::ssize(pActors))
        return refuseCast(cast, LSTR_SPELL_FAILED); // An empty slot of MM8's monster array, which isn't dead.
    Actor &actor = pActors[id];
    if (actor.hp > 0 || (actor.aiState != Dead && actor.aiState != Dying))
        return refuseCast(cast, LSTR_SPELL_FAILED);

    useNextSprite(sprite);
    initSprite(sprite, spellLevel, mastery, *cast);
    sprite.vPosition = actor.pos + Vec3f(0, 0, actor.height * 0.8f);
    sprite.spell_target_pid = Pid(OBJECT_Actor, id);
    sprite.Create(0, 0, 0, 0);
    if (actor.monsterInfo.level > levelCap)
        return refuseCast(cast, std::nullopt); // MM8 shows global.txt 750, which our MM8 strings skip.

    Actor::resurrect(id);
    actor.hp = std::min<int>(actor.hp, 10 * levelCap);
    return CAST_RESULT_SUCCEEDED;
}

static CastResult castDivineIntervention(CastSpellInfo *cast, int spellLevel, int mana, Duration &recoveryTime) {
    Character &caster = pParty->pCharacters[cast->casterCharacterIndex];
    if (caster.uNumDivineInterventionCastsThisDay >= 3)
        return refuseCast(cast, LSTR_SPELL_FAILED);
    spendMana(*cast, mana);
    for (int i = 0; i < std::ssize(pParty->pCharacters); i++) {
        Character &character = pParty->pCharacters[i];
        for (Condition condition : allConditions())
            if (condition != CONDITION_ZOMBIE)
                character.conditions.reset(condition);
        character.health = character.GetMaxHealth();
        character.mana = character.GetMaxMana();
        EngineIocContainer::ResolveSpellFxRenderer()->SetPlayerBuffAnim(cast->uSpellID, i);
    }
    caster.sAgeModifier = std::min(120, caster.sAgeModifier + 10);
    recoveryTime -= Duration::fromTicks(5 * spellLevel);
    ++caster.uNumDivineInterventionCastsThisDay;
    return CAST_RESULT_SUCCEEDED;
}

void spendMana(const CastSpellInfo &cast, int mana) {
    pParty->pCharacters[cast.casterCharacterIndex].SpendMana(mana);
}

CastResult refuseCast(CastSpellInfo *cast, std::optional<LstrId> text) {
    if (text)
        engine->_statusBar->setEvent(*text);
    pAudioPlayer->playUISound(spellFailSound());
    cast->uSpellID = SPELL_NONE;
    return CAST_RESULT_REFUSED;
}

Duration cureWindow(SpellId spell, Mastery mastery, int spellLevel) {
    switch (spell) {
    case SPELL_SPIRIT_REMOVE_CURSE:
    case SPELL_MIND_CURE_PARALYSIS:
    case SPELL_BODY_CURE_POISON:
        return mastery == MASTERY_MASTER ? Duration::fromDays(spellLevel) : Duration::fromHours(spellLevel);
    case SPELL_SPIRIT_RAISE_DEAD:
    case SPELL_MIND_CURE_INSANITY:
    case SPELL_BODY_CURE_DISEASE:
        return Duration::fromDays(spellLevel);
    case SPELL_SPIRIT_RESSURECTION:
        if (mastery == MASTERY_NOVICE)
            return Duration::fromMinutes(3 * spellLevel);
        return mastery == MASTERY_EXPERT ? Duration::fromHours(3 * spellLevel) : Duration::fromDays(3 * spellLevel);
    default:
        throw Exception("Spell {} has no MM8 cure window", std::to_underlying(spell));
    }
}

int fatePower(Mastery mastery, int spellLevel) {
    switch (mastery) {
    case MASTERY_EXPERT: return 2 * spellLevel;
    case MASTERY_MASTER: return 4 * spellLevel;
    case MASTERY_GRANDMASTER: return 6 * spellLevel;
    default: return spellLevel;
    }
}

int regenerationPower(Mastery mastery) {
    return std::to_underlying(mastery);
}

HourOfPowerDurations hourOfPowerDurations(Mastery mastery, int spellLevel) {
    int buffsPerLevel = 4;
    int hastePerLevel = 4;
    if (mastery == MASTERY_MASTER) {
        buffsPerLevel = 12;
        hastePerLevel = 12;
    } else if (mastery == MASTERY_GRANDMASTER) {
        buffsPerLevel = 15;
        hastePerLevel = 20;
    }
    return {Duration::fromMinutes(1 + 5 * buffsPerLevel * spellLevel), Duration::fromHours(1) + Duration::fromMinutes(hastePerLevel * spellLevel)};
}

CastResult castSharedSpell(CastSpellInfo *cast, int spellLevel, Mastery mastery, int mana, Duration &recoveryTime,
                           SpriteObject &sprite, Pid target, const AIDirection &direction) {
    switch (cast->uSpellID) {
    case SPELL_SPIRIT_SPIRIT_LASH: return castSpiritLash(cast, spellLevel, mastery, mana, sprite); // 0x428165
    case SPELL_SPIRIT_TURN_UNDEAD: return castTurnUndead(cast, spellLevel, mastery, mana, sprite); // 0x42A836
    case SPELL_MIND_TELEPATHY: return castTelepathy(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x42AF83
    case SPELL_MIND_CHARM: return castCharm(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x4279A5
    case SPELL_MIND_BERSERK: return castBerserk(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x42B151
    case SPELL_MIND_ENSLAVE: return castEnslave(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x42B261
    case SPELL_MIND_MASS_FEAR: return castMassFear(cast, spellLevel, mastery, mana, sprite); // 0x42B35E
    case SPELL_LIGHT_PARALYZE: return castParalyze(cast, spellLevel, mastery, mana, target); // 0x4277EE
    case SPELL_LIGHT_DESTROY_UNDEAD: return castDestroyUndead(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x4273C0
    case SPELL_LIGHT_DIVINE_INTERVENTION: return castDivineIntervention(cast, spellLevel, mana, recoveryTime); // 0x42C83F
    case SPELL_DARK_CONTROL_UNDEAD: return castControlUndead(cast, spellLevel, mastery, mana, sprite, target, direction); // 0x42CDF5
    case SPELL_DARK_REANIMATE: return castReanimate(cast, spellLevel, mastery, mana, sprite); // 0x42C927
    default:
        throw Exception("Spell {} has no MM8 shared case", std::to_underlying(cast->uSpellID));
    }
}

} // namespace mm8
