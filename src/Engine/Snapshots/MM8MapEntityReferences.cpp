#include "MM8MapEntityReferences.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8TypedItemGeneration.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/ActorEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static void requireEntityReference(bool valid, std::string_view field) {
    if (!valid)
        throw Exception("MM8 map entity has an unsupported {}", field);
}

static bool containsEntityId(const std::vector<int> &ids, int id) {
    return std::binary_search(ids.begin(), ids.end(), id);
}

static void normalizeEntityIds(std::vector<int> *ids) {
    std::sort(ids->begin(), ids->end());
    requireEntityReference(std::adjacent_find(ids->begin(), ids->end()) == ids->end(), "duplicate resource identity");
    requireEntityReference(std::ranges::all_of(*ids, [](int id) { return id >= 0; }), "negative resource identity");
}

MM8MapEntityContext::MM8MapEntityContext(GameTitle title, MM8MapEntityBindings bindings) : _bindings(std::move(bindings)) {
    requireEntityReference(title == GameTitle::MM8, "resource title");
    normalizeEntityIds(&_bindings.spells);
    normalizeEntityIds(&_bindings.hostilityGroups);
    std::ranges::sort(_bindings.monsters, {}, &MM8MapMonsterBinding::id);
    for (size_t index = 0; index < _bindings.monsters.size(); ++index) {
        requireEntityReference(_bindings.monsters[index].id > 0 && _bindings.monsters[index].id <= UINT16_MAX,
                               "monster resource identity");
        if (index)
            requireEntityReference(_bindings.monsters[index - 1].id != _bindings.monsters[index].id, "duplicate monster identity");
    }
    requireEntityReference(!_bindings.frames.empty() && !_bindings.objects.empty(), "missing sentinel resource rows");
    requireEntityReference(_bindings.npcCount > 0 && _bindings.uniqueNameCount > 0, "missing NPC/name resource rows");
}

static uint16_t findCopiedFrame(const SpriteFrameTable &frames, std::string_view name) {
    // FastFindSprite returns the real dummy frame 0 for absent names. Do not load or mutate the table here.
    for (uint16_t index : frames.pSpriteEFrames) {
        requireEntityReference(index < frames.pSpriteSFrames.size(), "sprite-name index");
        if (ascii::noCaseEquals(frames.pSpriteSFrames[index].spriteName, name))
            return index;
    }
    return 0;
}

MM8MapEntityContext makeMM8MapEntityContext(GameTitle title, const MonsterStats &stats, const MonsterList &monsters,
                                          const ObjectTable &objects, const SpriteFrameTable &frames,
                                          const SpellStats &spells, const HostilityTable &hostility, size_t npcCount) {
    requireEntityReference(title == GameTitle::MM8, "resource title");
    MM8MapEntityBindings bindings;
    bindings.npcCount = npcCount;
    bindings.uniqueNameCount = stats.uniqueNames.size();
    for (MonsterId id : stats.infos.indices()) {
        if (stats.infos[id].name.empty() || monsters.monsters[id].internalMonsterName.empty())
            continue;
        MM8MapMonsterBinding binding;
        binding.id = std::to_underlying(id);
        for (ActorAnimation animation : monsters.monsters[id].spriteNames.indices())
            binding.preparedFrames[std::to_underlying(animation)] = findCopiedFrame(frames, monsters.monsters[id].spriteNames[animation]);
        bindings.monsters.push_back(binding);
    }
    for (const SpriteFrame &frame : frames.pSpriteSFrames)
        bindings.frames.push_back({static_cast<bool>(frame.flags & SPRITE_FRAME_HAS_MORE), frame.frameLength.ticks(), frame.animationLength.ticks()});
    for (const ObjectData &object : objects.pObjects)
        bindings.objects.push_back({std::to_underlying(object.uObjectID), object.uSpriteID,
                                   static_cast<bool>(object.uFlags & OBJECT_DESC_NO_SPRITE),
                                   static_cast<bool>(object.uFlags & OBJECT_DESC_INTERACTABLE)});
    bindings.spells.push_back(std::to_underlying(SPELL_NONE));
    for (SpellId id : spells.pInfos.indices())
        if (!spells.pInfos[id].name.empty())
            bindings.spells.push_back(std::to_underlying(id));
    // This attack has a dedicated MM8 damage path and no SpellStats row (the table ends at Wing Buffet).
    for (SpellId spell : {SPELL_BOW_ARROW, SPELL_101, SPELL_BLASTER_PROJECTILE, SPELL_DRAGON_RANGED_ATTACK, SPELL_MM8_CANNONBALL})
        if (!std::ranges::contains(bindings.spells, std::to_underlying(spell)))
            bindings.spells.push_back(std::to_underlying(spell));
    for (MonsterType id : hostility.relations.indices())
        bindings.hostilityGroups.push_back(std::to_underlying(id));
    return MM8MapEntityContext(title, std::move(bindings));
}

static const MM8MapMonsterBinding &requireMonster(const MM8MapEntityBindings &bindings, int id) {
    auto position = std::ranges::lower_bound(bindings.monsters, id, {}, &MM8MapMonsterBinding::id);
    requireEntityReference(position != bindings.monsters.end() && position->id == id, "populated monster resource");
    return *position;
}

static void requireFrame(const MM8MapEntityBindings &bindings, size_t root) {
    requireEntityReference(root < bindings.frames.size(), "sprite-frame root");
    // InitializeSprite walks to the terminal frame even when this root's animationLength is zero.
    for (size_t index = root; ; ++index) {
        requireEntityReference(index < bindings.frames.size(), "unterminated sprite-frame sequence");
        const auto &frame = bindings.frames[index];
        requireEntityReference(frame.frameTicks >= 0 && frame.animationTicks >= 0, "negative sprite-frame duration");
        if (!frame.hasMore)
            break;
    }
}

static void requireJoinedSkill(uint16_t joined) {
    const auto [level, mastery] = CombinedSkillValue::fromJoinedUnchecked(joined);
    requireEntityReference(CombinedSkillValue::isValid(level, mastery), "actor joined spell skill");
    // The current runtime cannot retain competing mastery bits or the unused high bits of this owned field.
    requireEntityReference(CombinedSkillValue(level, mastery).joined() == joined, "noncanonical actor joined spell skill");
}

static void requirePidWidth(uint32_t raw) {
    requireEntityReference(raw <= UINT16_MAX, "consumed packed PID width");
}

static void requireSource(uint32_t raw, size_t actors, size_t sprites, const MM8MapEntityShape &shape, bool eventSource) {
    requirePidWidth(raw);
    const Pid pid = Pid::fromPacked(raw);
    switch (pid.type()) {
        case OBJECT_None:
            requireEntityReference(!pid, "source PID sentinel");
            break;
        case OBJECT_Actor:
            requireEntityReference(static_cast<size_t>(pid.id()) < actors, "source actor PID");
            break;
        case OBJECT_Character:
            requireEntityReference(static_cast<size_t>(pid.id()) < shape.nativeRosterCount, "retained character source PID");
            break;
        case OBJECT_Sprite:
            // EVT CastSpell uses this exact non-owning sentinel; it is not a sprite-vector index.
            requireEntityReference(eventSource && (pid.id() == 1000 || static_cast<size_t>(pid.id()) < sprites), "source sprite PID");
            break;
        default:
            requireEntityReference(false, "source PID role");
    }
}

static void requireTarget(uint32_t raw, size_t actors, size_t sprites, const MM8MapEntityShape &shape) {
    requirePidWidth(raw);
    const Pid pid = Pid::fromPacked(raw);
    const size_t id = pid.id();
    switch (pid.type()) {
        case OBJECT_None:
        case OBJECT_Light:
            break; // These types do not index an object owner in current target consumers.
        case OBJECT_Actor:
            requireEntityReference(id < actors, "target actor PID");
            break;
        case OBJECT_Character:
            requireEntityReference(id < shape.occupiedCharacterCount, "occupied character target PID");
            break;
        case OBJECT_Sprite:
            requireEntityReference(id < sprites, "target sprite PID");
            break;
        case OBJECT_Decoration:
            requireEntityReference(id < shape.decorationCount, "target decoration PID");
            break;
        case OBJECT_Door:
            requireEntityReference(shape.indoor && id < shape.doorCount, "target door PID");
            break;
        case OBJECT_Face:
            if (shape.indoor) {
                requireEntityReference(id < shape.indoorFaceCount, "target indoor face PID");
            } else {
                const size_t model = id >> 6;
                requireEntityReference(model < shape.modelFaceCounts.size() && (id & 63) < shape.modelFaceCounts[model], "target outdoor face PID");
            }
            break;
    }
}

static void requireActorEnums(const MonsterInfo_MM7 &info) {
    requireEntityReference(info.movementType <= std::to_underlying(MONSTER_MOVEMENT_TYPE_STATIONARY), "monster movement enum");
    requireEntityReference(info.aiType <= std::to_underlying(MONSTER_AI_AGGRESSIVE), "monster AI enum");
    requireEntityReference(info.hostilityType <= std::to_underlying(HOSTILITY_LAST), "monster hostility enum");
    requireEntityReference(info.specialAttackType <= std::to_underlying(SPECIAL_ATTACK_LAST), "monster special-attack enum");
    requireEntityReference(info.specialAbilityType <= std::to_underlying(MONSTER_SPECIAL_ABILITY_LAST), "monster special-ability enum");
    auto damage = [](int type) {
        switch (static_cast<DamageType>(type)) {
            case DAMAGE_FIRE: case DAMAGE_AIR: case DAMAGE_WATER: case DAMAGE_EARTH: case DAMAGE_PHYSICAL:
            case DAMAGE_MAGIC: case DAMAGE_SPIRIT: case DAMAGE_MIND: case DAMAGE_BODY: case DAMAGE_LIGHT:
            case DAMAGE_DARK: case DAMAGE_ENERGY: case DAMAGE_DRAGON:
                return true;
            default:
                return false;
        }
    };
    requireEntityReference(damage(info.attack1Type) && damage(info.attack2Type), "monster attack damage enum");
    auto projectile = [](int type) {
        return (type >= std::to_underlying(MONSTER_PROJECTILE_NONE) && type <= std::to_underlying(MONSTER_PROJECTILE_DARK_BOLT)) ||
               type == std::to_underlying(MONSTER_PROJECTILE_ENERGY_BOLT);
    };
    requireEntityReference(projectile(info.attack1MissileType) && projectile(info.attack2MissileType), "monster missile enum");
    // These are the domains accepted by the current generator, not a claim about every native treasure code.
    const bool levelSevenScroll = info.treasureLevel == std::to_underlying(ITEM_TREASURE_LEVEL_7) &&
        info.treasureType == std::to_underlying(RANDOM_ITEM_SPELL_SCROLL);
    requireEntityReference(info.treasureLevel <= std::to_underlying(ITEM_TREASURE_LEVEL_LAST_RANDOM) || levelSevenScroll,
        "monster treasure level");
    if (info.treasureLevel)
        requireEntityReference(info.treasureType <= mm8::kSecondGemItemFamily, "monster treasure selector");
}

static bool hasMonsterSpellConsumer(int spell) {
    // Actor::AI_SpellAttack has a default assertion. Named SpellStats membership alone cannot admit these calls.
    switch (static_cast<SpellId>(spell)) {
        case SPELL_FIRE_FIRE_BOLT: case SPELL_FIRE_FIREBALL: case SPELL_FIRE_INCINERATE:
        case SPELL_AIR_LIGHTNING_BOLT: case SPELL_WATER_ICE_BOLT: case SPELL_WATER_ICE_BLAST:
        case SPELL_WATER_ACID_BURST: case SPELL_EARTH_BLADES: case SPELL_EARTH_ROCK_BLAST:
        case SPELL_MIND_MIND_BLAST: case SPELL_MIND_PSYCHIC_SHOCK: case SPELL_BODY_HARM:
        case SPELL_LIGHT_LIGHT_BOLT: case SPELL_DARK_TOXIC_CLOUD: case SPELL_DARK_DRAGON_BREATH:
        case SPELL_FIRE_HASTE: case SPELL_FIRE_METEOR_SHOWER: case SPELL_AIR_SPARKS:
        case SPELL_WATER_POISON_SPRAY: case SPELL_AIR_SHIELD: case SPELL_EARTH_STONESKIN:
        case SPELL_SPIRIT_BLESS: case SPELL_SPIRIT_FATE: case SPELL_SPIRIT_HEROISM:
        case SPELL_BODY_HAMMERHANDS: case SPELL_BODY_FIRST_AID: case SPELL_BODY_POWER_CURE:
        case SPELL_LIGHT_PARALYZE: case SPELL_LIGHT_DISPEL_MAGIC: case SPELL_LIGHT_DAY_OF_PROTECTION:
        case SPELL_LIGHT_HOUR_OF_POWER: case SPELL_DARK_SHARPMETAL: case SPELL_DARK_PAIN_REFLECTION:
        case SPELL_FIRE_INFERNO: case SPELL_SPIRIT_SPIRIT_LASH: case SPELL_LIGHT_PRISMATIC_LIGHT:
        case SPELL_AIR_IMPLOSION: case SPELL_EARTH_MASS_DISTORTION: case SPELL_LIGHT_DAY_OF_THE_GODS:
            return true;
        default:
            return false;
    }
}

void validateMM8MapEntityReferences(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                    const MM8MapEntityContext &context, const MM8MapEntityShape &shape) {
    const auto &bindings = context.bindings();
    requireEntityReference(shape.nativeRosterCount >= 50 && shape.nativeRosterCount <= size_t{Pid::ID_MAX} + 1 &&
        (shape.allowExtendedRoster || shape.nativeRosterCount == 50) && shape.occupiedCharacterCount <= 5, "retained party reference shape");
    requireEntityReference(actors.size() <= Pid::ID_MAX + 1 && sprites.size() <= Pid::ID_MAX + 1, "world PID capacity");
    for (const Actor_MM7 &actor : actors) {
        const auto &monster = requireMonster(bindings, actor.monsterInfo.id);
        if (actor.monsterId != std::to_underlying(MONSTER_INVALID))
            requireMonster(bindings, actor.monsterId);
        requireEntityReference(actor.npcId >= 0 && static_cast<size_t>(actor.npcId) < bindings.npcCount, "native NPC link");
        requireEntityReference(actor.uniqueNameIndex >= 0 && static_cast<size_t>(actor.uniqueNameIndex) < bindings.uniqueNameCount, "unique monster name");
        requireEntityReference(actor.hostilityGroup <= INT32_MAX, "hostility-table group width");
        const int group = actor.hostilityGroup == 0 ? std::to_underlying(monsterTypeForMonsterId(static_cast<MonsterId>(actor.monsterInfo.id))) :
                          actor.hostilityGroup == 9999 ? 0 : static_cast<int>(actor.hostilityGroup);
        requireEntityReference(containsEntityId(bindings.hostilityGroups, group), "hostility-table group");
        requireJoinedSkill(actor.monsterInfo.spell1SkillMastery);
        requireJoinedSkill(actor.monsterInfo.spell2SkillMastery);
        const bool inactive = actor.aiState == std::to_underlying(Removed) || actor.aiState == std::to_underlying(Disabled);
        requireEntityReference(actor.aiState >= 0 && actor.aiState <= std::to_underlying(Disabled), "actor state enum");
        for (uint16_t frame : monster.preparedFrames)
            requireFrame(bindings, frame);
        // Outdoor load updates animation before replacing saved sprite IDs from the monster description.
        if (shape.preserveSavedActorFrames && !inactive)
            for (uint16_t frame : actor.spriteIds)
                requireFrame(bindings, frame);
        const bool outdoorInitializes = !shape.preserveSavedActorFrames && !shape.indoor && !(actor.attributes & std::to_underlying(ACTOR_UNKNOW7));
        const bool forcedDead = !inactive && (actor.hp == 0 || actor.monsterInfo.hp == 0);
        if (outdoorInitializes && !(actor.attributes & std::to_underlying(ACTOR_UNKNOW11))) {
            if (actor.aiState == std::to_underlying(Dead) || forcedDead)
                requireFrame(bindings, actor.spriteIds[std::to_underlying(ANIM_Dead)]);
            else
                requireEntityReference(actor.aiState != std::to_underlying(Stoned) && actor.aiState != std::to_underlying(Paralyzed), "outdoor animation state");
        }
        if (inactive)
            continue; // These payloads are not consumed until an explicit resurrection/reinitialization changes state.
        requireEntityReference(actor.currentActionAnimation <= std::to_underlying(ANIM_Last), "actor animation enum");
        requireActorEnums(actor.monsterInfo);
        if (actor.monsterInfo.spell1UseChance && actor.monsterInfo.spell1Id != std::to_underlying(SPELL_NONE) &&
            (!containsEntityId(bindings.spells, actor.monsterInfo.spell1Id) || !hasMonsterSpellConsumer(actor.monsterInfo.spell1Id)))
            throw Exception("MM8 monster {} has unsupported spell-1 {}", actor.monsterInfo.id, actor.monsterInfo.spell1Id);
        if (actor.monsterInfo.spell2UseChance && actor.monsterInfo.spell2Id != std::to_underlying(SPELL_NONE) &&
            (!containsEntityId(bindings.spells, actor.monsterInfo.spell2Id) || !hasMonsterSpellConsumer(actor.monsterInfo.spell2Id)))
            throw Exception("MM8 monster {} has unsupported spell-2 {}", actor.monsterInfo.id, actor.monsterInfo.spell2Id);
        if (actor.monsterInfo.specialAbilityType == std::to_underlying(MONSTER_SPECIAL_ABILITY_SUMMON)) {
            const auto summon = static_cast<MonsterId>(actor.monsterInfo.field_3C_some_special_attack);
            requireMonster(bindings, std::to_underlying(summon));
            const auto type = monsterTypeForMonsterId(summon);
            const int extra = actor.monsterInfo.specialAbilityDamageDiceRolls;
            for (int tier = 0; tier != 3; ++tier)
                if (extra == 0 || tier == (extra <= 3 ? extra - 1 : 0))
                    requireMonster(bindings, std::to_underlying(monsterIdForMonsterTypeAndTier(type, static_cast<MonsterTier>(tier))));
        }
        requireSource(actor.summonerId, actors.size(), sprites.size(), shape, false);
        requireSource(actor.lastCharacterIdToHit, actors.size(), sprites.size(), shape, false);
    }
    for (const SpriteObject_MM7 &sprite : sprites) {
        const bool attached = sprite.uAttributes & std::to_underlying(SPRITE_ATTACHED_TO_HEAD);
        if (attached) {
            // UpdateObjects reads this before checking descriptor0 and currently has an off-by-one bounds guard.
            requirePidWidth(sprite.spell_target_pid);
            const Pid target = Pid::fromPacked(sprite.spell_target_pid);
            requireEntityReference(target.type() == OBJECT_Actor && static_cast<size_t>(target.id()) < actors.size(), "attached actor target PID");
        }
        if (!sprite.objectDescId)
            continue;
        requireEntityReference(sprite.objectDescId < bindings.objects.size(), "object descriptor index");
        const auto &object = bindings.objects[sprite.objectDescId];
        if (sprite.uSpellID == std::to_underlying(SPELL_MM8_CANNONBALL)) {
            requireEntityReference(containsEntityId(bindings.spells, sprite.uSpellID), "cannon spell resource");
            requireEntityReference(sprite.spell_caster_pid == Pid::sprite(1000).packed() && sprite.spell_target_pid == 0,
                "cannon event source and empty target");
            requireEntityReference(!attached && (sprite.uAttributes & std::to_underlying(SPRITE_IGNORE_RANGE)) &&
                sprite.containing_item.itemId == 0, "cannon event packet flags and empty item");
            requireEntityReference(sprite.spell_level >= 0 && sprite.spell_level <= 255 &&
                sprite.spell_skill >= std::to_underlying(MASTERY_NOVICE) &&
                sprite.spell_skill <= std::to_underlying(MASTERY_GRANDMASTER), "cannon native level and mastery");
            requireEntityReference(sprite.spellCasterAbility >= std::to_underlying(ABILITY_ATTACK1) &&
                sprite.spellCasterAbility <= std::to_underlying(ABILITY_SPECIAL), "cannon caster ability");
            requireEntityReference(sprite.spriteId == mm8::kCannonLaunchObject || sprite.spriteId == mm8::kCannonImpactObject,
                "cannon object identity");
            const auto first = std::ranges::find(bindings.objects, sprite.spriteId, &MM8MapObjectBinding::spriteId);
            requireEntityReference(first != bindings.objects.end() && first - bindings.objects.begin() == sprite.objectDescId,
                "first cannon object descriptor");
            requireEntityReference(sprite.spriteId != mm8::kCannonLaunchObject || object.interactable,
                "cannon launch collision consumer");
        }
        if (!object.noSprite)
            requireFrame(bindings, object.frame);
        // spriteId selects impact behavior independently of the descriptor; do not require their IDs to be equal.
        requireEntityReference(std::ranges::any_of(bindings.objects, [&](const auto &row) { return row.spriteId == sprite.spriteId; }), "sprite resource identity");
        requireSource(sprite.spell_caster_pid, actors.size(), sprites.size(), shape, true);
        if (!attached)
            requireTarget(sprite.spell_target_pid, actors.size(), sprites.size(), shape);
        if (object.interactable) {
            requireEntityReference(containsEntityId(bindings.spells, sprite.uSpellID), "sprite spell resource");
            requireEntityReference(sprite.spell_skill >= std::to_underlying(MASTERY_NONE) && sprite.spell_skill <= std::to_underlying(MASTERY_LAST), "sprite spell mastery");
            requireEntityReference(sprite.spellCasterAbility >= std::to_underlying(ABILITY_ATTACK1) && sprite.spellCasterAbility <= std::to_underlying(ABILITY_SPECIAL), "sprite caster ability");
        }
        if (shape.indoor && !attached)
            requireEntityReference(sprite.uSectorID >= 0 && static_cast<size_t>(sprite.uSectorID) < shape.sectorCount, "sprite indoor sector");
    }
}
