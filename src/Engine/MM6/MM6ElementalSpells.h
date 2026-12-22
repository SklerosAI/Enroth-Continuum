#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Interaction.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/LocalizationEnums.h"
#include "Engine/MM6/MM6EventSpell.h"
#include "Engine/MM6/MM6MonsterDamage.h"
#include "Engine/MM6/MM6MonsterFamily.h"
#include "Engine/MM6/MM6PartyBuffs.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6StandardBonusMap.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM6PowerCureRules.h"
#include "Engine/Spells/MM6TimedCureRules.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/mm7_data.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Math/TrigLut.h"

namespace mm6 {

/**
 * What the cast queue asks the player to pick before one of the `isElementalCast` spells takes effect.
 */
enum class ElementalTarget {
    ELEMENTAL_TARGET_NONE,
    ELEMENTAL_TARGET_MONSTER_IN_TURN_BASED, // A monster, asked for only in turn-based mode and only when the cast brings none.
    ELEMENTAL_TARGET_CHARACTER,
    ELEMENTAL_TARGET_OBJECT, // An item on the ground, a corpse, a decoration or a wall to work from afar.
};
using enum ElementalTarget;

/**
 * @offset 0x422000
 *
 * @param spell                         Spell of `isElementalCast`.
 * @param mastery                       Caster's mastery of the spell's school.
 * @return                              What the cast asks the player to pick. Haste, Shield and Stone Skin take one
 *                                      character below Expert and the whole party from Expert on. Lucky Day,
 *                                      Meditation, Precision, Speed and Power take one character below Master.
 */
inline ElementalTarget elementalTarget(SpellId spell, Mastery mastery) {
    switch (std::to_underlying(spell)) {
        case 6: case 11: case 20: case 24: case 26: case 30: case 32: case 34: case 37: case 39: case 42: case 44:
        case 58: case 61: case 63: case 65: case 70: case 76: case 81: case 82: case 86: case 87: case 90: case 92: case 93: case 95: case 97: case 99:
            return ELEMENTAL_TARGET_MONSTER_IN_TURN_BASED;
        case 5: case 17: case 38:
            return mastery == MASTERY_NOVICE ? ELEMENTAL_TARGET_CHARACTER : ELEMENTAL_TARGET_NONE;
        case 48: case 56: case 59: case 73: case 75:
            return mastery == MASTERY_MASTER ? ELEMENTAL_TARGET_NONE : ELEMENTAL_TARGET_CHARACTER;
        case 40: case 49: case 53: case 55: case 57: case 60: case 64: case 72: case 74:
            return ELEMENTAL_TARGET_CHARACTER;
        case 66:
            return ELEMENTAL_TARGET_OBJECT;
        default:
            return ELEMENTAL_TARGET_NONE;
    }
}

/**
 * @param spell                         Fire Blast or Poison Spray.
 * @param mastery                       Caster's mastery, Normal to Master.
 * @return                              Shots of Fire Blast, 3, 5 or 7, and of Poison Spray, 1, 3 or 5.
 */
inline int sprayShots(SpellId spell, Mastery mastery) {
    return 2 * masteryRank(mastery) + (spell == SPELL_FIRE_BLAST ? 1 : -1);
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @return                              Meteors of Meteor Shower and stars of Starburst, 8, 12 or 16.
 */
inline int skyfallCount(Mastery mastery) {
    return 4 + 4 * masteryRank(mastery);
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param spellLevel                    Caster's spell level.
 * @return                              How long Turn to Stone holds a monster, 5, 10 or 20 minutes per level.
 */
inline Duration turnToStoneDuration(Mastery mastery, int spellLevel) {
    return Duration::fromMinutes(5 * spellLevel * (1 << (masteryRank(mastery) - 1)));
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param spellLevel                    Caster's spell level.
 * @return                              How much Lucky Day, Meditation, Precision, Speed and Power raise their stats,
 *                                      10 plus 2 per level at Normal and 3 from Expert on. The Expert descriptions say
 *                                      2, MM6.exe gives 3.
 */
inline int statBuffPower(Mastery mastery, int spellLevel) {
    return (mastery == MASTERY_NOVICE ? 2 : 3) * spellLevel + 10;
}

/**
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param spellLevel                    Caster's spell level.
 * @return                              How long Charm holds a monster, 3, 6 or 12 minutes per level.
 */
inline Duration charmDuration(Mastery mastery, int spellLevel) {
    return Duration::fromMinutes(3 * spellLevel * (1 << (masteryRank(mastery) - 1)));
}

/**
 * Actor buff slot of Feeblemind, which keeps a monster from casting. MM6 actor buffs keep their original slots, the
 * shared name of this one is MM7's armor halving.
 */
inline constexpr ActorBuff kFeeblemindBuff = static_cast<ActorBuff>(8);

/**
 * @offset 0x421E90
 *
 * @param monster                       Monster a spell tries to stun or turn to stone.
 * @param rng                           Game RNG.
 * @return                              Whether the monster fails its save against magic. A monster immune to magic
 *                                      never does.
 */
inline bool failsMagicSave(const MonsterInfo &monster, RandomEngine &rng) {
    const int resistance = monsterResistanceToDamage(monster, DAMAGE_MAGIC);
    if (resistance >= 200)
        return false;
    return rng.random(monster.level + resistance + 30) < 30;
}

/**
 * Lands a Stun on a monster. A monster that fails its save loses 2 recovery ticks per spell level plus 10, or 4 per
 * level from Expert on, and is thrown back. One that saves stops dead.
 *
 * @offset 0x4319A7
 *
 * @param monster                       Monster the Stun object hit.
 * @param sprite                        Stun object.
 * @param direction                     Direction the object flew in.
 */
inline void stunMonster(Actor &monster, const SpriteObject &sprite, const Vec3f &direction) {
    int knockback = 0;
    if (failsMagicSave(monster.monsterInfo, *grng)) {
        Duration recovery = Duration::fromTicks((sprite.spell_skill == MASTERY_NOVICE ? 2 : 4) * sprite.spell_level + 10);
        if (!pParty->bTurnBasedModeOn)
            recovery = debug_combat_recovery_mul * flt_debugrecmod3 * recovery;
        monster.monsterInfo.recoveryTime += recovery;
        knockback = 10;
    }
    monster.velocity = 50 * knockback * direction;
}

namespace detail {

inline void setObject(SpriteObject &sprite, int objectId) {
    sprite.spriteId = static_cast<SpriteId>(objectId);
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
}

inline void launch(SpriteObject &sprite, int yaw, int pitch, int casterSlot) {
    sprite.uFacing = yaw;
    const int speed = pObjectTable->pObjects[sprite.uObjectDescID].uSpeed;
    if (sprite.Create(yaw, pitch, speed, casterSlot) != -1 && pParty->bTurnBasedModeOn)
        ++pTurnEngine->pending_actions;
}

/**
 * @offset 0x45BF20
 * @return                              Nearest visible MM6 corpse within 4096, or null when there is none.
 */
inline Actor *corpseInViewport() {
    Actor *nearest = nullptr;
    float nearestDepth = 4096;
    for (int index = 0; index < render->uNumBillboardsToDraw; index++) {
        const int billboard = render->pSortedBillboardRenderListD3D[index]->sParentBillboardID;
        if (billboard == -1)
            continue;
        const Pid pid = pBillboardRenderList[billboard].object_pid;
        if (pid.type() != OBJECT_Actor)
            continue;
        Actor &actor = pActors[pid.id()];
        if (actor.aiState != Dead && !(actor.aiState == Summoned && actor.hp <= 0))
            continue;
        const float depth = pBillboardRenderList[billboard].view_space_z;
        if (depth <= nearestDepth && engine->vis->DoesRayIntersectBillboard(4096, index)) {
            nearest = &actor;
            nearestDepth = depth;
        }
    }
    return nearest;
}

/**
 * @offset 0x429179
 * @param actor                         Visible corpse to animate.
 * @param sprite                        Reanimate effect with its spell fields set.
 * @param mastery                       Dark mastery, Normal to Master.
 * @param level                         Dark skill level.
 * @return                              Whether the corpse was weak enough to rise.
 */
inline bool reanimateCorpse(Actor &actor, SpriteObject &sprite, Mastery mastery, int level) {
    setObject(sprite, 9001);
    sprite.vPosition = actor.pos + Vec3f(0, 0, actor.height * 0.8);
    sprite.spell_target_pid = Pid::actor(actor.id);
    sprite.Create(0, 0, 0, 0);
    if (actor.monsterInfo.hp > 10 * masteryRank(mastery) * level)
        return false;
    actor.currentActionTime = 0_ticks;
    actor.aiState = Resurrected;
    actor.currentActionAnimation = ANIM_Dying;
    actor.currentActionLength = pSpriteFrameTable->pSpriteSFrames[actor.spriteIds[ANIM_Dying]].animationLength;
    actor.hp = actor.monsterInfo.hp;
    Actor::playSound(actor.id, ACTOR_DEATH_SOUND);
    actor.UpdateAnimation();
    actor.monsterInfo.hostilityType = pMonsterStats->infos[actor.monsterInfo.id].hostilityType;
    actor.monsterInfo.treasureDropChance = 0;
    actor.monsterInfo.goldDiceRolls = 0;
    actor.monsterInfo.goldDiceSides = 0;
    actor.monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_INVALID;
    actor.monsterInfo.treasureType = RANDOM_ITEM_ANY;
    return true;
}

inline void burnInPlace(SpriteObject &sprite, Actor &actor) {
    sprite.vPosition = actor.pos + Vec3f(0, 0, actor.height * 0.8);
    sprite.spell_target_pid = Pid(OBJECT_Actor, actor.id);
    Actor::DamageMonsterFromParty(Pid(OBJECT_Sprite, sprite.Create(0, 0, 0, 0)), actor.id, Vec3f());
}

inline void buffCharacters(CharacterBuff buff, int power, Duration duration, Mastery mastery, int targetCharacterIndex) {
    for (int i = 0; i < pParty->pCharacters.size(); i++) {
        Character &character = pParty->pCharacters[i];
        if (mastery == MASTERY_NOVICE && i != targetCharacterIndex)
            continue;
        if (buff == CHARACTER_BUFF_HASTE && character.IsWeak())
            continue; // Haste passes a weak character by.
        character.pCharacterBuffs[buff].Apply(pParty->GetPlayingTime() + duration, mastery, power, 0, -1);
    }
}

inline void buffStats(std::initializer_list<CharacterBuff> buffs, Mastery mastery, int level, int targetCharacterIndex) {
    const int power = statBuffPower(mastery, level);
    for (int i = 0; i < pParty->pCharacters.size(); i++)
        if (mastery == MASTERY_MASTER || i == targetCharacterIndex)
            for (CharacterBuff buff : buffs)
                pParty->pCharacters[i].pCharacterBuffs[buff].Apply(pParty->GetPlayingTime() + Duration::fromHours(level), mastery, power, 0, -1);
}

inline void telekinesis(Pid target) {
    const int id = target.id();
    switch (target.type()) {
        case OBJECT_Sprite:
            ItemInteraction(id);
            break;
        case OBJECT_Actor:
            pActors[id].LootActor();
            break;
        case OBJECT_Decoration:
            OpenedTelekinesis = true;
            DecorationInteraction(id, target);
            break;
        case OBJECT_Face:
            OpenedTelekinesis = true;
            runEvent(EvtContext(EVT_SOURCE_MAP, uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces[id].eventId : pOutdoor->face(target).eventId, target));
            break;
        default:
            break;
    }
}

inline void cure(SpellId spell, Mastery mastery, int level, Character &character, TimedCureWindow window) {
    applyTimedCure(spell, mastery, level, pParty->GetPlayingTime(), character.conditions, window);
}

inline void cureAndWeaken(SpellId spell, Mastery mastery, int level, Character &character, TimedCureWindow window) {
    if (!character.conditions.has(timedCureCondition(spell)))
        return;
    if (!character.conditions.has(CONDITION_WEAK))
        character.playReaction(SPEECH_WEAK);
    cure(spell, mastery, level, character, window);
    character.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime()); // Also when the spell came too late, MM6.exe 0x427ADB.
}

inline void shareLife(Mastery mastery, int level) {
    std::vector<Character *> sharing;
    int pool = masteryRank(mastery) * level;
    for (Character &character : pParty->pCharacters) {
        if (character.conditions.hasAny({CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS, CONDITION_DEAD,
                                         CONDITION_PETRIFIED, CONDITION_ERADICATED}))
            continue;
        sharing.push_back(&character);
        pool += character.health;
    }
    if (sharing.empty())
        return;
    const int share = pool / static_cast<int>(sharing.size());
    for (Character *character : sharing)
        character->health = std::min(share, character->GetMaxHealth());
}

} // namespace detail

/**
 * Runs MM6 Enchant Item on an item. The chance is 10 percent per skill point. Only a regular item with no bonus that
 * isn't broken can be enchanted, and a weapon only by a Master. A weapon worth less than 250 gold, or anything else
 * worth less than 450, is too poor. A failed roll or a poor item breaks the item. Normal gives a standard bonus with
 * the strength of treasure level 2. Expert and Master give one with the strength of level 3 four times in five, and
 * otherwise a special bonus of the two lowest ranks. A weapon always gets the special bonus.
 *
 * @offset 0x4254C3
 *
 * @param item                          Item the player picked.
 * @param spellLevel                    Caster's spell level.
 * @param mastery                       Caster's mastery, Normal to Master.
 * @param table                         MM6 item table.
 * @param rng                           Game RNG.
 * @return                              Nothing when the item got its bonus, otherwise the status line of the failure.
 */
inline std::optional<LstrId> enchantItem(Item &item, int spellLevel, Mastery mastery, const ItemTable &table, RandomEngine &rng) {
    const ItemType type = table.items[item.itemId].type;
    const bool weapon = type <= ITEM_TYPE_BOW;
    if (std::to_underlying(item.itemId) > 134 || type > ITEM_TYPE_AMULET || (weapon && mastery != MASTERY_MASTER) ||
        item.specialEnchantment != ITEM_ENCHANTMENT_NULL || item.standardEnchantment || item.standardEnchantmentStrength != 0 ||
        item.IsBroken())
        return LSTR_SPELL_FAILED;

    auto setRaw = [&item](int offset, int value) {
        if (item.mm6RawRecord)
            item.mm6RawRecord->setWord(offset, value);
    };
    auto setBroken = [&item] {
        item.SetBroken();
        if (item.mm6RawRecord)
            item.mm6RawRecord->setWord(20, item.mm6RawRecord->conditionRaw() | 2);
    };
    const bool poor = item.GetValue() < (weapon ? 250 : 450);
    if (rng.random(100) >= 10 * spellLevel || poor) {
        setBroken();
        return poor ? LSTR_ITEM_IS_NOT_OF_HIGH_ENOUGH_QUALITY : LSTR_SPELL_FAILED;
    }

    if (mastery == MASTERY_NOVICE || (rng.random(100) < 80 && !weapon)) {
        int total = 0;
        for (Attribute attribute : kStandardBonusAttributes)
            total += table.standardEnchantments[attribute].chanceByItemType[type];
        if (total == 0)
            return LSTR_SPELL_FAILED;
        const int roll = rng.random(total);
        int index = 0;
        int sum = table.standardEnchantments[kStandardBonusAttributes[0]].chanceByItemType[type];
        while (sum <= roll) // MM6.exe 0x425704 stops at a sum equal to the roll, which can pick a bonus with no chance.
            sum += table.standardEnchantments[kStandardBonusAttributes[++index]].chanceByItemType[type];
        const Segment<int> strength = table.standardEnchantmentRangeByTreasureLevel[mastery == MASTERY_NOVICE ? ITEM_TREASURE_LEVEL_2 : ITEM_TREASURE_LEVEL_3];
        item.standardEnchantment = kStandardBonusAttributes[index];
        item.standardEnchantmentStrength = strength.front() + rng.random(strength.back() - strength.front() + 1);
        setRaw(4, index + 1);
        setRaw(8, item.standardEnchantmentStrength);
        return {};
    }

    auto weight = [&](ItemEnchantment enchantment) {
        const SpecialEnchantmentData &row = table.specialEnchantments[enchantment];
        if (std::to_underlying(enchantment) > 58)
            return 0; // MM6.exe loads 59 rows of spcitems.txt, but its pickers stop after 58 (0x449ECB).
        return row.enchantmentLevel <= 1 ? static_cast<int>(row.chanceByItemType[type]) : 0;
    };
    int total = 0;
    for (ItemEnchantment enchantment : table.specialEnchantments.indices())
        total += weight(enchantment);
    if (total == 0)
        return LSTR_SPELL_FAILED;
    const int roll = rng.random(total);
    int sum = 0;
    for (ItemEnchantment enchantment : table.specialEnchantments.indices()) {
        sum += weight(enchantment);
        if (sum > roll) {
            item.specialEnchantment = enchantment;
            setRaw(12, std::to_underlying(enchantment));
            break;
        }
    }
    return {};
}

/**
 * A queued player cast of a spell of `isElementalCast`.
 */
struct ElementalCast {
    SpellId spell = SPELL_NONE;
    int casterIndex = 0;
    int targetCharacterIndex = -1; // Character the player picked, for the spells that ask for one.
    Pid target; // Monster the spell aims at, or none.
    int yaw = 0; // Direction toward the target, or the party's view when there is none.
    int pitch = 0;
    float distance = 0;
    int spellLevel = 0;
    Mastery mastery = MASTERY_NONE;
    bool starburstRangeFix = false; // `gameplay.fix_starburst`.
    TimedCureWindow cureWindow = TIMED_CURE_WINDOW_ORIGINAL;
};

/**
 * Runs the effect of an MM6 player cast of a spell of `isElementalCast`, as the cases of MM6.exe's cast routine do.
 * The caller spends the spell points, sets the recovery and plays the spell sound after a cast that took effect.
 *
 * @offset 0x422580
 *
 * @param cast                          Queued cast, see `isElementalCast`.
 * @param sprite                        Spell sprite with the spell's object, level, mastery and caster set.
 * @return                              Nothing when the spell took effect. Otherwise the status line of a cast that
 *                                      MM6 turns down, which costs neither spell points nor recovery.
 */
inline std::optional<LstrId> castElementalSpell(const ElementalCast &cast, SpriteObject &sprite) {
    const int level = cast.spellLevel;
    const bool indoors = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const int objectId = std::to_underlying(sprite.spriteId);
    const Duration buffDuration = blessAndHeroismDuration(cast.mastery, level); // Haste, Shield and Stone Skin share it.

    sprite.vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 3);
    sprite.uSectorID = pIndoor->GetSector(sprite.vPosition);
    sprite.spell_target_pid = cast.target;
    sprite.field_60_distance_related_prolly_lod = cast.distance;
    if (pParty->bTurnBasedModeOn)
        sprite.uAttributes |= SPRITE_HALT_TURN_BASED;

    switch (std::to_underlying(cast.spell)) {
        case 5: { // Haste lasts an hour and 4 minutes plus a minute per level, 3 at Master.
            const Duration duration = Duration::fromMinutes(64 + (cast.mastery == MASTERY_MASTER ? 3 : 1) * level);
            detail::buffCharacters(CHARACTER_BUFF_HASTE, 0, duration, cast.mastery, cast.targetCharacterIndex);
            break;
        }
        case 17:
            detail::buffCharacters(CHARACTER_BUFF_SHIELD, 0, buffDuration, cast.mastery, cast.targetCharacterIndex);
            break;
        case 38:
            detail::buffCharacters(CHARACTER_BUFF_STONESKIN, level + 5, buffDuration, cast.mastery, cast.targetCharacterIndex);
            break;
        case 23:
            for (Character &character : pParty->pCharacters)
                applyTimedCure(cast.spell, cast.mastery, level, pParty->GetPlayingTime(), character.conditions, cast.cureWindow);
            break;
        case 40: case 49: case 57: case 60: case 72: case 74:
            detail::cure(cast.spell, cast.mastery, level, pParty->pCharacters[cast.targetCharacterIndex], cast.cureWindow);
            break;
        case 53: case 55: case 64:
            detail::cureAndWeaken(cast.spell, cast.mastery, level, pParty->pCharacters[cast.targetCharacterIndex], cast.cureWindow);
            break;
        case 48:
            detail::buffStats({CHARACTER_BUFF_LUCK}, cast.mastery, level, cast.targetCharacterIndex);
            break;
        case 56:
            detail::buffStats({CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_PERSONALITY}, cast.mastery, level, cast.targetCharacterIndex);
            break;
        case 59:
            detail::buffStats({CHARACTER_BUFF_ACCURACY}, cast.mastery, level, cast.targetCharacterIndex);
            break;
        case 73:
            detail::buffStats({CHARACTER_BUFF_SPEED}, cast.mastery, level, cast.targetCharacterIndex);
            break;
        case 75:
            detail::buffStats({CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_ENDURANCE}, cast.mastery, level, cast.targetCharacterIndex);
            break;
        case 77:
            for (Character &character : pParty->pCharacters)
                character.Heal(powerCureHealAmount(cast.spell, cast.mastery, level));
            break;
        case 62:
            for (Actor *actor : render->getActorsInViewport(4096))
                if (!isUndead(actor->monsterInfo.id) && failsMagicSave(actor->monsterInfo, *grng))
                    actor->buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(3 * level), cast.mastery, 0, 0, -1);
            break;
        case 91: {
            detail::setObject(sprite, 9021);
            int affected = 0;
            for (Actor *actor : render->getActorsInViewport(4096)) {
                if (affected++ == 100)
                    break;
                if (!failsMagicSave(actor->monsterInfo, *grng))
                    continue;
                sprite.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8);
                sprite.spell_target_pid = Pid::actor(actor->id);
                sprite.Create(0, 0, 0, 0);
                actor->buffs[static_cast<ActorBuff>(2)].Apply(pParty->GetPlayingTime() + Duration::fromMinutes((masteryRank(cast.mastery) + 1) * level),
                                                           cast.mastery, 0, 0, -1);
            }
            break;
        }
        case 92: {
            const int count = 2 * masteryRank(cast.mastery) + 1;
            const int arc = 60 * TrigLUT.uIntegerDoublePi / 360;
            for (int offset = -arc / 2; offset <= arc / 2; offset += arc / (count - 1))
                detail::launch(sprite, cast.yaw + offset, cast.pitch, cast.casterIndex + 1);
            break;
        }
        case 94:
            applyDayOfProtection(pParty, cast.mastery, level);
            break;
        case 96: {
            if (indoors || (pParty->uCurrentHour >= 5 && pParty->uCurrentHour < 21))
                return LSTR_SPELL_FAILED;
            detail::setObject(sprite, 9071);
            const int amount = grng->randomDice(level, 4);
            int affected = 0;
            for (Actor *actor : render->getActorsInViewport(4096)) {
                if (affected++ == 100)
                    break;
                sprite.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8);
                sprite.spell_target_pid = Pid::actor(actor->id);
                sprite.Create(0, 0, 0, 0);
                actor->hp -= amount; // MM6.exe 0x429933 bypasses resistance and awards no experience.
                if (actor->hp < 0)
                    Actor::Die(actor->id);
                else
                    Actor::AI_Pain(actor->id, Pid::character(cast.casterIndex), 0);
            }
            for (Character &character : pParty->pCharacters)
                character.Heal(amount);
            break;
        }
        case 98: {
            Character &caster = pParty->pCharacters[cast.casterIndex];
            if (indoors)
                return LSTR_CANT_CAST_ARMAGEDDON_INDOORS;
            if (caster.uNumArmageddonCasts >= masteryRank(cast.mastery) || pParty->armageddon_timer)
                return LSTR_SPELL_FAILED;
            pParty->armageddon_timer = 256_ticks;
            pParty->armageddonDamage = level;
            pParty->armageddonForceCount = 0;
            ++caster.uNumArmageddonCasts;
            if (pParty->bTurnBasedModeOn)
                ++pTurnEngine->pending_actions;
            for (int rock = 0; rock < 50; rock++) {
                const int x = grng->random(4096) - 2048;
                const int y = grng->random(4096) - 2048;
                const Vec3f pos = pParty->pos + Vec3f(x, y, 0);
                const int height = pOutdoor->pTerrain.heightByPos(pos);
                SpriteObject::dropItemAt(static_cast<SpriteId>(4070), Vec3f(pos.x, pos.y, height + 16), 500 + grng->random(500));
            }
            break;
        }
        case 84: {
            if (!indoors)
                return LSTR_CANT_CAST_PRISMATIC_LIGHT_OUTDOORS;
            detail::setObject(sprite, objectId + 1);
            int affected = 0;
            for (Actor *actor : render->getActorsInViewport(4096)) {
                if (affected++ == 100)
                    break;
                detail::burnInPlace(sprite, *actor);
            }
            break;
        }
        case 85:
            applyHourOfPower(pParty, cast.mastery, level);
            break;
        case 87:
            if (indoors || pParty->uCurrentHour < 5 || pParty->uCurrentHour >= 21)
                return LSTR_SPELL_FAILED;
            detail::launch(sprite, cast.yaw, cast.pitch, cast.casterIndex + 1);
            break;
        case 83:
            applyDayOfGods(pParty, cast.mastery, level);
            break;
        case 80: {
            detail::setObject(sprite, objectId + 1);
            int affected = 0;
            for (Actor *actor : render->getActorsInViewport(4096)) {
                if (affected++ == 100)
                    break;
                if (failsMagicSave(actor->monsterInfo, *grng)) {
                    for (int buff = std::to_underlying(ACTOR_BUFF_FIRST); buff <= std::to_underlying(kFeeblemindBuff); buff++)
                        actor->buffs[static_cast<ActorBuff>(buff)].Reset();
                }
                sprite.vPosition = actor->pos + Vec3f(0, 0, actor->height * 0.8);
                sprite.spell_target_pid = Pid::actor(actor->id);
                sprite.Create(0, 0, 0, 0);
            }
            break;
        }
        case 50:
            pParty->pPartyBuffs[guardianAngelBuff].Apply(pParty->GetPlayingTime() + Duration::fromHours(level), cast.mastery, 0, 0, -1);
            break;
        case 52: // Turn Undead lasts 3 minutes per level and 3 seconds.
            for (Actor *actor : render->getActorsInViewport(4096))
                if (isUndead(actor->monsterInfo.id))
                    actor->buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + Duration::fromSeconds(180 * level + 3), cast.mastery, 0, 0, -1);
            break;
        case 54:
            detail::shareLife(cast.mastery, level);
            break;
        case 66:
            detail::telekinesis(cast.target);
            break;
        case 6: case 11: case 20: case 24: case 30: case 32: case 34: case 37: case 39: case 42: case 44: case 58: case 61:
        case 63: case 65: case 70: case 76: case 81: case 82: case 86: case 90: case 93: case 95: case 97: case 99:
            detail::launch(sprite, cast.yaw, cast.pitch, cast.casterIndex + 1);
            break;
        case 8: case 26: {
            const int shots = sprayShots(cast.spell, cast.mastery);
            // Fire Blast spreads around the way the party faces, Poison Spray around the way to its target.
            const int yaw = cast.spell == SPELL_FIRE_BLAST ? pParty->_viewYaw : cast.yaw;
            const int pitch = cast.spell == SPELL_FIRE_BLAST ? pParty->_viewPitch : cast.pitch;
            const int arc = 60 * TrigLUT.uIntegerDoublePi / 360;
            if (shots == 1) {
                detail::launch(sprite, yaw, pitch, cast.casterIndex + 1);
            } else {
                for (int offset = -(arc / 2); offset <= arc / 2; offset += arc / (shots - 1))
                    detail::launch(sprite, yaw + offset, pitch, cast.casterIndex + 1);
            }
            break;
        }
        case 7: { // Ring of Fire reaches 512 units at Normal and 1024 above.
            std::array<int, 100> actors;
            const size_t count = pParty->immolationAffectedActors(actors.data(), actors.size(), cast.mastery == MASTERY_NOVICE ? 512 : 1024);
            sprite.uAttributes = 0;
            detail::setObject(sprite, objectId + 1);
            for (size_t i = 0; i < count; i++)
                detail::burnInPlace(sprite, pActors[actors[i]]);
            break;
        }
        case 10: {
            if (!indoors)
                return LSTR_CANT_CAST_INFERNO_OUTDOORS;
            sprite.uAttributes = 0;
            detail::setObject(sprite, objectId + 1);
            for (Actor *actor : render->getActorsInViewport(4096))
                detail::burnInPlace(sprite, *actor);
            break;
        }
        case 9: case 22: {
            if (indoors)
                return cast.spell == SPELL_METEOR_SHOWER ? LSTR_CANT_CAST_METEOR_SHOWER_INDOORS : LSTR_CANT_CAST_STARBURST_INDOORS;
            Pid target = cast.target;
            if (cast.starburstRangeFix && target.type() == OBJECT_Actor && (pActors[target.id()].pos - pParty->pos).length() > 5120)
                target = Pid();
            Vec3f center;
            if (target.type() == OBJECT_Actor) {
                center = pActors[target.id()].pos;
            } else { // 2048 units ahead of the party.
                center = pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw) * 2048, TrigLUT.sin(pParty->_viewYaw) * 2048, 0);
            }
            sprite.spell_target_pid = target.type() == OBJECT_Actor ? target : Pid();
            int dx = 0;
            int dy = 0;
            for (int i = skyfallCount(cast.mastery); i > 0; i--) {
                const int originHeight = grng->random(1000);
                const int pitch = TrigLUT.atan2(std::sqrt(dx * dx + dy * dy), originHeight - 2500);
                const int yaw = TrigLUT.atan2(dx, dy);
                sprite.vPosition = center + Vec3f(0, 0, originHeight + 2500);
                sprite.uSectorID = 0;
                sprite.field_60_distance_related_prolly_lod = stru_50C198._427546(originHeight + 2500);
                detail::launch(sprite, yaw, pitch, 0);
                dx = grng->random(1024) - 512;
                dy = grng->random(1024) - 512;
            }
            break;
        }
        case 41: // Rock Blast rolls off the way the party faces, whatever stands there.
            detail::launch(sprite, pParty->_viewYaw, pParty->_viewPitch, cast.casterIndex + 1);
            break;
        case 43: // Death Blossom is lobbed 45 degrees up.
            if (indoors)
                return LSTR_SPELL_FAILED;
            sprite.field_60_distance_related_prolly_lod = 0;
            detail::launch(sprite, pParty->_viewYaw, TrigLUT.uIntegerHalfPi / 2, 0);
            break;
        default:
            throw std::runtime_error("MM6 spell has no elemental player cast");
    }
    return {};
}

/**
 * Applies the explosion of a character's own spell to a character, as the original character hit routine does. The
 * damage is the spell's damage on a monster, and the character resists it by the spell's element.
 *
 * @offset 0x4320CD
 *
 * @param sprite                        Exploding object that a character launched.
 * @param targetCharacter               Index of the character caught in the blast.
 */
inline void damageCharacterFromPartySpell(const SpriteObject &sprite, int targetCharacter) {
    const std::optional<SpellDamageTag> &tag = pSpellStats->pInfos[sprite.uSpellID].mm6DamageTag;
    if (!tag)
        throw std::runtime_error("MM6 player spell has no damage tag");
    const int damage = playerSpellDamage(sprite.uSpellID, sprite.spell_level & 0x3F, 0, *grng);
    pParty->pCharacters[targetCharacter].receiveDamage(damage, spellDamageType(*tag));
    pParty->setDelayedReaction(SPEECH_DAMAGED_PARTY, sprite.spell_caster_pid.id());
}

/**
 * @param sprite                        Object in flight.
 * @return                              Whether `processPlayerObjectImpact` handles this object when a character
 *                                      launched it.
 */
inline bool isElementalObject(const SpriteObject &sprite) {
    switch (std::to_underlying(sprite.spriteId)) {
        case 1050: case 1070: case 1080: case 1100: case 2080: case 2100: case 3010: case 3030: case 3070: case 3090:
        case 3092: case 4000: case 4030: case 4050: case 4070: case 4080: case 4090: case 4100: case 6020: case 6050:
        case 6070: case 6090: case 7030: case 7090: case 8030: case 8040: case 8080: case 8090: case 9010: case 9030: case 9040: case 9060: case 9080: case 9100:
            return true;
        default:
            return false;
    }
}

/**
 * Handles an object of a player's spell hitting something, as the original object collision routine does. Bolts hit
 * and turn into their impact object. Fireball and Death Blossom explode over 512 units. Meteors and stars fly through
 * monsters and explode on the ground. Rock Blast bounces off walls and explodes on a creature or when its time is up.
 * Ice Blast bursts into seven shards 45 degrees apart. Turn to Stone, Charm and Feeblemind put their buff on a
 * monster that fails its magic save, and vanish otherwise.
 *
 * @offset 0x45C670
 *
 * @param spriteIndex                   Index of the object in `pSpriteObjects`, see `isElementalObject`.
 * @param target                        What it hit.
 * @return                              Whether the object flies on.
 */
inline bool processPlayerObjectImpact(int spriteIndex, Pid target) {
    SpriteObject &object = pSpriteObjects[spriteIndex];
    const int objectId = std::to_underlying(object.spriteId);
    const Pid self(OBJECT_Sprite, spriteIndex);
    auto becomeImpact = [&](int impactId) {
        detail::setObject(object, impactId);
        if (object.uObjectDescID == 0)
            SpriteObject::Remove(spriteIndex);
        object.spellSpriteStop();
    };

    switch (objectId) {
        case 1080: case 2100:
            if (target.type() == OBJECT_Actor)
                return true;
            [[fallthrough]];
        case 1050: case 4090: case 9080:
            becomeImpact(objectId + 1);
            pushAoeAttack(self, 512, object.vPosition, ABILITY_ATTACK1);
            break;
        case 4070:
            if (target.type() == OBJECT_Face || target.type() == OBJECT_Decoration || target.type() == OBJECT_None)
                return true;
            becomeImpact(objectId + 1);
            pushAoeAttack(self, 512, object.vPosition, ABILITY_ATTACK1);
            break;
        case 3090: {
            detail::setObject(object, 3092);
            object.vVelocity = Vec3f();
            SpriteObject shard = object;
            for (int i = 1; i <= 7; i++)
                shard.Create(object.uFacing + i * TrigLUT.uIntegerQuarterPi, 0, 1000, 0);
            SpriteObject::Remove(spriteIndex);
            pAudioPlayer->playSpellSound(shard.uSpellID, true, SOUND_MODE_PID, self);
            return false;
        }
        case 3092:
            becomeImpact(3091);
            applySpellSpriteDamage(spriteIndex, target);
            break;
        case 9010:
            if (target.type() == OBJECT_Face || target.type() == OBJECT_Decoration || target.type() == OBJECT_None)
                return true;
            applySpellSpriteDamage(spriteIndex, target);
            becomeImpact(objectId + 1);
            break;
        case 9060:
            if (target.type() == OBJECT_Actor && grng->random(100) < (masteryRank(object.spell_skill) + 2) * object.spell_level &&
                failsMagicSave(pActors[target.id()].monsterInfo, *grng)) {
                Actor &actor = pActors[target.id()];
                if (engine->config->gameplay.FixFingerDeathBug.value())
                    pParty->GivePartyExp(pMonsterStats->infos[actor.monsterInfo.id].exp);
                Actor::Die(actor.id);
            }
            becomeImpact(objectId + 1);
            break;
        case 8040:
            if (target.type() == OBJECT_Actor && isUndead(pActors[target.id()].monsterInfo.id))
                applySpellSpriteDamage(spriteIndex, target);
            becomeImpact(objectId + 1);
            break;
        case 4080: case 6050: case 6070: case 8030: case 8080: case 9040: {
            if (target.type() != OBJECT_Actor || !failsMagicSave(pActors[target.id()].monsterInfo, *grng)) {
                SpriteObject::Remove(spriteIndex);
                return false;
            }
            Actor &actor = pActors[target.id()];
            const Time now = pParty->GetPlayingTime();
            if (objectId == 4080 || objectId == 8080) {
                actor.aiState = Standing;
                actor.UpdateAnimation();
                const ActorBuff buff = objectId == 4080 ? ACTOR_BUFF_STONED : ACTOR_BUFF_PARALYZED;
                const Duration duration = objectId == 4080 ? turnToStoneDuration(object.spell_skill, object.spell_level) : Duration::fromMinutes(3 * object.spell_level);
                actor.buffs[buff].Apply(now + duration, object.spell_skill, 0, 0, -1);
            } else if (objectId == 6050) {
                actor.buffs[ACTOR_BUFF_CHARM].Apply(now + charmDuration(object.spell_skill, object.spell_level), object.spell_skill, 0, 0, -1);
            } else if (objectId == 9040) {
                actor.buffs[ACTOR_BUFF_SHRINK].Apply(now + Duration::fromMinutes(5 * object.spell_level), object.spell_skill,
                                                  masteryRank(object.spell_skill) + 1, 0, -1);
            } else if (objectId == 8030) {
                actor.buffs[ACTOR_BUFF_SLOWED].Apply(now + Duration::fromMinutes(3 * object.spell_level), object.spell_skill, 0, 0, -1);
            } else {
                actor.buffs[kFeeblemindBuff].Apply(now + Duration::fromMinutes(5 * object.spell_level), object.spell_skill, 0, 0, -1);
            }
            becomeImpact(objectId + 1);
            break;
        }
        default:
            applySpellSpriteDamage(spriteIndex, target);
            becomeImpact(objectId + 1);
            break;
    }
    const bool statusEffect = objectId == 4080 || objectId == 6050 || objectId == 6070 || objectId == 8030 || objectId == 8080 || objectId == 9040;
    pAudioPlayer->playSpellSound(object.uSpellID, !statusEffect, SOUND_MODE_PID, self);
    return false;
}

} // namespace mm6
