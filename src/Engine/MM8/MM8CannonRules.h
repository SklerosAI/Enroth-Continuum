#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Pid.h"

#include "Library/Geometry/Vec.h"

class RandomEngine;

namespace mm8 {

inline constexpr int kCannonNativeSpell = 136;
inline constexpr int kCannonLaunchObject = 560;
inline constexpr int kCannonImpactObject = 561;
inline constexpr int kCannonAreaRadius = 512;

/** Observed selected-original behavior, including its out-of-domain type/sound reads. No memory alias is retained. */
enum class CannonCompatibilityPolicy {
    SelectedGog,
};

struct CannonCompatibility {
    DamageType damageType;
    int castSound;
    int impactSound;
};

/** These are explicit compatibility values, not a declared native spell-text/sound row or a GrayFace correction. */
CannonCompatibility cannonCompatibility(CannonCompatibilityPolicy policy);

/** The instruction decoder already adds one. This function only applies the original effective-mastery clamp. */
Mastery normalizeCannonEventMastery(Mastery decodedMastery);
/** For raw native byte consumers only; do not apply this to an already decoded EVT instruction. */
Mastery decodeCannonEventMastery(int rawMastery);

struct CannonEventRequest {
    int nativeSpell = kCannonNativeSpell;
    Mastery mastery = MASTERY_NOVICE; // Already decoded, before the original clamp.
    int level = 0; // Native unsigned byte, including zero.
    Vec3f from;
    Vec3f to; // Exactly all zero selects the current party eye; a near-zero authored target remains explicit.
    Vec3f partyEye;
    Pid source = Pid::sprite(1000); // Script sentinel, never a live sprite-vector index or an owned object.
    Pid target; // The native producer leaves the target PID empty, independently of the target position.
};

/** Copied launch inputs only. Construction performs no lookup, allocation, world mutation, sound or RNG call. */
struct CannonEventLaunch {
    Vec3f from;
    Vec3f targetPosition;
    Vec3f delta;
    float distance;
    Mastery mastery;
    int level;
    Pid source;
    Pid target;
};

/**
 * Validate exact native136/event source/empty target, the native level byte and finite coordinate conversion image.
 * The signed32 coordinate bounds include INT32_MAX rounded to 2^31 by the existing native-to-float conversion.
 * Party eye may be fractional and is consumed only for the zero-target sentinel. A coincident target is valid.
 * Descriptor lookup, yaw/pitch, gravity and object lifetime remain the launch consumer's responsibility.
 */
CannonEventLaunch makeCannonEventLaunch(const CannonEventRequest &request);

enum class CannonImpactAction {
    PassThrough,
    TransformAndQueueAreaDamage,
    RemoveAndQueueAreaDamage,
};

struct CannonImpactPlan {
    CannonImpactAction action;
    int objectId;
    int areaRadius;
    bool stopVelocityAndResetAge;
};

/**
 * Plan an already eligible native560 impact: Actor contact passes through, other contacts seek561 then enqueue512 AoE.
 * Absence of561 removes the visible object before the deferred damage request; its packet still needs an owner.
 * This does not classify shared water/lifetime removal paths or dereference a collision/source PID.
 */
CannonImpactPlan cannonImpactPlan(ObjectType collisionType, bool hasImpactDescriptor);

/**
 * Before resistance: level dice, sides4/6/8/10 by effective mastery, no additive damage. Validates before any draw.
 * Exactly level calls to random(sides), including zero draws for level0. Target selection and resistance are separate.
 */
int rollCannonDamage(int level, Mastery mastery, RandomEngine &random);

} // namespace mm8
