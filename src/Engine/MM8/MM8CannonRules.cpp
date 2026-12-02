#include "MM8CannonRules.h"

#include <cmath>

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

void requireCannon(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 event cannon has an invalid {}", field);
}

bool coordinate(float value, bool integral) {
    // Both endpoints are intentional: converting native INT32_MAX to float rounds upward to 2147483648.
    return std::isfinite(value) && value >= -2147483648.0f && value <= 2147483648.0f &&
        (!integral || std::trunc(value) == value);
}

bool coordinates(Vec3f value, bool integral) {
    return coordinate(value.x, integral) && coordinate(value.y, integral) && coordinate(value.z, integral);
}

void requireLevel(int level) {
    requireCannon(level >= 0 && level <= 255, "native level byte");
}

} // namespace

CannonCompatibility cannonCompatibility(CannonCompatibilityPolicy policy) {
    requireCannon(policy == CannonCompatibilityPolicy::SelectedGog, "compatibility policy");
    return {DAMAGE_FIRE, 3, 4};
}

Mastery normalizeCannonEventMastery(Mastery decodedMastery) {
    return decodedMastery >= MASTERY_NOVICE && decodedMastery <= MASTERY_GRANDMASTER ? decodedMastery : MASTERY_NOVICE;
}

Mastery decodeCannonEventMastery(int rawMastery) {
    requireCannon(rawMastery >= 0 && rawMastery <= 255, "native mastery byte");
    return normalizeCannonEventMastery(static_cast<Mastery>(rawMastery + 1));
}

CannonEventLaunch makeCannonEventLaunch(const CannonEventRequest &request) {
    requireCannon(request.nativeSpell == kCannonNativeSpell, "native spell identity");
    requireCannon(request.source == Pid::sprite(1000), "event source sentinel");
    requireCannon(request.target == Pid(), "empty event target PID");
    requireLevel(request.level);
    requireCannon(coordinates(request.from, true) && coordinates(request.to, true), "native coordinate vector");
    const bool partyTarget = request.to == Vec3f();
    if (partyTarget)
        requireCannon(coordinates(request.partyEye, false), "party eye vector");
    const Vec3f target = partyTarget ? request.partyEye : request.to;
    const Vec3f delta = target - request.from; // Subtract floats, never overflowing the signed native coordinate words.
    const float distance = delta.length();
    requireCannon(std::isfinite(distance), "target distance");
    return {request.from, target, delta, distance > 1.0f ? distance : 1.0f,
        normalizeCannonEventMastery(request.mastery), request.level, request.source, request.target};
}

CannonImpactPlan cannonImpactPlan(ObjectType collisionType, bool hasImpactDescriptor) {
    requireCannon(collisionType >= OBJECT_None && collisionType <= OBJECT_Light, "collision type");
    if (collisionType == OBJECT_Actor)
        return {CannonImpactAction::PassThrough, kCannonLaunchObject, 0, false};
    return {hasImpactDescriptor ? CannonImpactAction::TransformAndQueueAreaDamage : CannonImpactAction::RemoveAndQueueAreaDamage,
        kCannonImpactObject, kCannonAreaRadius, true};
}

int rollCannonDamage(int level, Mastery mastery, RandomEngine &random) {
    requireLevel(level);
    requireCannon(mastery >= MASTERY_NOVICE && mastery <= MASTERY_GRANDMASTER, "effective damage mastery");
    const int sides = 2 + 2 * static_cast<int>(mastery);
    int result = 0;
    for (int die = 0; die < level; ++die)
        result += random.random(sides) + 1;
    return result;
}

} // namespace mm8
