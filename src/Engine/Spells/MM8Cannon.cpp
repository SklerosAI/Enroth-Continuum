#include "MM8Cannon.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Tables/ObjectTable.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"

namespace mm8 {

static void requireMM8CannonWorld() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !pParty || !pObjectTable ||
        engine->_currentLoadedMapId == MAP_INVALID ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw Exception("MM8 event cannon requires its selected loaded MM8 world");
}

// Native _ftol truncates to a qword, then its caller consumes EAX or AL. The request's signed32 coordinate image
// bounds every input here to less than 2^34, so the int64 conversion is representable even at the extreme endpoints.
static uint64_t nativeTruncatedBits(double value) {
    if (!std::isfinite(value) || value < -17179869184.0 || value > 17179869184.0)
        throw Exception("MM8 cannon angular/distance conversion exceeds its native coordinate image");
    return static_cast<uint64_t>(static_cast<int64_t>(value));
}

static int nativeAngleWord(double value) {
    return std::bit_cast<int32_t>(static_cast<uint32_t>(nativeTruncatedBits(value)));
}

static uint16_t cannonDescriptor(SpriteId id, bool required) {
    const auto index = pObjectTable->ObjectIDByItemID(id); // Native uses the first matching row, including duplicates.
    if ((!index && required) || index > UINT16_MAX || index >= pObjectTable->pObjects.size())
        throw Exception("MM8 event cannon has no representable selected object descriptor");
    return static_cast<uint16_t>(index);
}

void requireCannonPacket(const SpriteObject &sprite) {
    requireMM8CannonWorld();
    if (sprite.uSpellID != SPELL_MM8_CANNONBALL || sprite.mm8OpaqueSpellId ||
        sprite.spell_caster_pid != Pid::sprite(1000) || sprite.spell_target_pid ||
        sprite.spell_level < 0 || sprite.spell_level > 255 ||
        sprite.spell_skill < MASTERY_NOVICE || sprite.spell_skill > MASTERY_GRANDMASTER ||
        !(sprite.uAttributes & SPRITE_IGNORE_RANGE) || sprite.attachedToActor() ||
        sprite.spellCasterAbility < ABILITY_ATTACK1 || sprite.spellCasterAbility > ABILITY_SPECIAL ||
        (sprite.spriteId != static_cast<SpriteId>(kCannonLaunchObject) && sprite.spriteId != static_cast<SpriteId>(kCannonImpactObject)) ||
        sprite.containing_item.itemId != ITEM_NULL)
        throw Exception("MM8 cannon requires the dedicated native event packet");
    if (sprite.uObjectDescID) {
        if (sprite.uObjectDescID != cannonDescriptor(sprite.spriteId, true) ||
            (sprite.spriteId == static_cast<SpriteId>(kCannonLaunchObject) &&
             !(pObjectTable->pObjects[sprite.uObjectDescID].uFlags & OBJECT_DESC_INTERACTABLE)))
            throw Exception("MM8 cannon requires its first matching selected object descriptor");
    } else if (sprite.spriteId != static_cast<SpriteId>(kCannonImpactObject)) {
        throw Exception("MM8 cannon launch has no active object descriptor");
    }
}

int castCannonEvent(const CannonEventRequest &request) {
    requireMM8CannonWorld();
    const auto launch = makeCannonEventLaunch(request);
    const auto descriptor = cannonDescriptor(static_cast<SpriteId>(kCannonLaunchObject), true);
    if (!(pObjectTable->pObjects[descriptor].uFlags & OBJECT_DESC_INTERACTABLE))
        throw Exception("MM8 event cannon launch descriptor has no collision consumer");
    // Match Create's allocation policy before it can append or publish. Every emitted audio/AoE PID must fit.
    size_t destination = 0;
    while (destination < pSpriteObjects.size() &&
           (pSpriteObjects[destination].uObjectDescID || isPendingCannonSource(destination)))
        ++destination;
    if (destination > Pid::ID_MAX)
        throw Exception("MM8 event cannon has no representable free sprite PID");
    int yaw = 0;
    int pitch = 0;
    if (launch.delta.length() > 1.0f) {
        // Native stores each square as float before the horizontal sqrt, then truncates each angle argument.
        const double xSquared = static_cast<double>(launch.delta.x * launch.delta.x);
        const double ySquared = static_cast<double>(launch.delta.y * launch.delta.y);
        const double horizontal = std::sqrt(xSquared + ySquared);
        yaw = TrigLUT.atan2(nativeAngleWord(launch.delta.x), nativeAngleWord(launch.delta.y));
        pitch = TrigLUT.atan2(nativeAngleWord(horizontal), nativeAngleWord(launch.delta.z));
    }
    const char distanceByte = std::bit_cast<char>(static_cast<uint8_t>(nativeTruncatedBits(launch.distance)));
    SpriteObject sprite;
    // A native newly constructed shot owns a zero NULL item, not a raw-unbacked concrete/foreign item fallback.
    applyMM8WorldItem(captureMM8DefaultNullItem(sprite.containing_item), MM8InventoryContext({}), &sprite.containing_item);
    sprite.spriteId = static_cast<SpriteId>(kCannonLaunchObject);
    sprite.uObjectDescID = descriptor;
    sprite.uSpellID = SPELL_MM8_CANNONBALL;
    sprite.spell_level = launch.level;
    sprite.spell_skill = launch.mastery;
    sprite.vPosition = launch.from;
    sprite.uAttributes = SPRITE_IGNORE_RANGE;
    sprite.uSectorID = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->GetSector(launch.from) : 0;
    sprite.field_60_distance_related_prolly_lod = distanceByte;
    sprite.spell_caster_pid = launch.source;
    sprite.spell_target_pid = launch.target;
    sprite.uFacing = yaw;
    const int index = sprite.Create(yaw, pitch, pObjectTable->pObjects[descriptor].uSpeed, 0);
    if (index >= 0) {
        const auto policy = cannonCompatibility(CannonCompatibilityPolicy::SelectedGog);
        pAudioPlayer->playSound(static_cast<SoundId>(policy.castSound), SOUND_MODE_PID, Pid::sprite(index));
    }
    return index;
}

bool isPendingCannonSource(size_t spriteIndex) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || spriteIndex >= pSpriteObjects.size() || spriteIndex > Pid::ID_MAX)
        return false;
    const auto &sprite = pSpriteObjects[spriteIndex];
    return sprite.uSpellID == SPELL_MM8_CANNONBALL && sprite.spell_caster_pid == Pid::sprite(1000) &&
        std::ranges::any_of(attackList, [&](const AttackDescription &attack) {
            return !attack.isMelee && attack.pid == Pid::sprite(static_cast<int>(spriteIndex));
        });
}

bool processCannonImpact(size_t spriteIndex, Pid collision) {
    requireMM8CannonWorld();
    if (spriteIndex >= pSpriteObjects.size() || spriteIndex > Pid::ID_MAX)
        throw Exception("MM8 cannon impact has no source sprite");
    requireCannonPacket(pSpriteObjects[spriteIndex]);
    if (pSpriteObjects[spriteIndex].spriteId == static_cast<SpriteId>(kCannonImpactObject)) {
        // The visual/removed impact packet cannot queue damage a second time. A selected impact visual may finish
        // on a later collision/lifetime path; the current original table has no such descriptor at all.
        if (pSpriteObjects[spriteIndex].uObjectDescID)
            SpriteObject::Remove(spriteIndex);
        return false;
    }
    const auto &source = pSpriteObjects[spriteIndex];
    if (!source.uObjectDescID || source.uObjectDescID >= pObjectTable->pObjects.size() ||
        pObjectTable->pObjects[source.uObjectDescID].uObjectID != static_cast<SpriteId>(kCannonLaunchObject))
        throw Exception("MM8 cannon impact has no matching active launch descriptor");
    if (collision.type() == OBJECT_Actor)
        return true; // Native passes through actor contact: no direct damage, sound, reset, removal or AoE.
    const auto descriptor = cannonDescriptor(static_cast<SpriteId>(kCannonImpactObject), false);
    const auto plan = cannonImpactPlan(collision.type(), descriptor != 0);
    pSpriteObjects[spriteIndex].spriteId = static_cast<SpriteId>(plan.objectId);
    pSpriteObjects[spriteIndex].uObjectDescID = descriptor;
    if (plan.action == CannonImpactAction::RemoveAndQueueAreaDamage)
        SpriteObject::Remove(spriteIndex);
    pSpriteObjects[spriteIndex].spellSpriteStop();
    const auto position = pSpriteObjects[spriteIndex].vPosition;
    const auto ability = pSpriteObjects[spriteIndex].spellCasterAbility;
    pushAoeAttack(Pid::sprite(static_cast<int>(spriteIndex)), plan.areaRadius, position, ability);
    const auto policy = cannonCompatibility(CannonCompatibilityPolicy::SelectedGog);
    pAudioPlayer->playSound(static_cast<SoundId>(policy.impactSound), SOUND_MODE_PID, Pid::sprite(static_cast<int>(spriteIndex)));
    return false;
}

} // namespace mm8
