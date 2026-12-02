#include <array>
#include <climits>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8Spells.h"

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

class CannonDraws : public RandomEngine {
 public:
    virtual int random(int high) override {
        bounds.push_back(high);
        return upper ? high - 1 : 0;
    }
    virtual float randomFloat() override {
        ADD_FAILURE() << "Cannon dice must not use floating-point random draws";
        return 0;
    }
    virtual int peek(int) const override { return 0; }
    virtual void seed(int) override { bounds.clear(); }

    bool upper = false;
    std::vector<int> bounds;
};

static mm8::CannonEventRequest cannonRequest() {
    mm8::CannonEventRequest result;
    result.mastery = MASTERY_EXPERT;
    result.level = 1;
    result.from = Vec3f(10, 20, 30);
    result.to = Vec3f(13, 24, 30);
    result.partyEye = Vec3f(-10.5f, 7.25f, 100.5f);
    return result;
}

UNIT_TEST(MM8CannonRules, SelectedGogPolicyIsExplicitAndDoesNotAdmitABookSpell) {
    const auto policy = mm8::cannonCompatibility(mm8::CannonCompatibilityPolicy::SelectedGog);
    EXPECT_EQ(policy.damageType, DAMAGE_FIRE);
    EXPECT_EQ(policy.castSound, 3);
    EXPECT_EQ(policy.impactSound, 4);
    EXPECT_THROW((void)mm8::cannonCompatibility(static_cast<mm8::CannonCompatibilityPolicy>(-1)), Exception);
    EXPECT_FALSE(mm8::engineSpell(mm8::kCannonNativeSpell));
    EXPECT_EQ(mm8::kCannonLaunchObject, 560);
    EXPECT_EQ(mm8::kCannonImpactObject, 561);
}

UNIT_TEST(MM8CannonRules, RawAndAlreadyDecodedMasteryAreSeparateContracts) {
    const std::array<Mastery, 4> masteries = {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER};
    for (int raw = 0; raw <= 255; ++raw) {
        SCOPED_TRACE(raw);
        EXPECT_EQ(mm8::decodeCannonEventMastery(raw), raw < 4 ? masteries[raw] : MASTERY_NOVICE);
    }
    for (Mastery mastery : masteries)
        EXPECT_EQ(mm8::normalizeCannonEventMastery(mastery), mastery); // No second increment after EVT decoding.
    for (int invalid : {INT_MIN, -1, 0, 5, 256, INT_MAX})
        EXPECT_EQ(mm8::normalizeCannonEventMastery(static_cast<Mastery>(invalid)), MASTERY_NOVICE);
    EXPECT_THROW((void)mm8::decodeCannonEventMastery(-1), Exception);
    EXPECT_THROW((void)mm8::decodeCannonEventMastery(256), Exception);
}

UNIT_TEST(MM8CannonRules, EventLaunchCopiesTheScriptSentinelAndExactTargetSemantics) {
    auto request = cannonRequest();
    const auto explicitTarget = mm8::makeCannonEventLaunch(request);
    EXPECT_EQ(explicitTarget.from, request.from);
    EXPECT_EQ(explicitTarget.targetPosition, request.to);
    EXPECT_EQ(explicitTarget.delta, Vec3f(3, 4, 0));
    EXPECT_EQ(explicitTarget.distance, 5.0f);
    EXPECT_EQ(explicitTarget.source, Pid::sprite(1000)); // Not an index into any live sprite vector.
    EXPECT_EQ(explicitTarget.target, Pid());
    EXPECT_EQ(explicitTarget.mastery, MASTERY_EXPERT);
    EXPECT_EQ(explicitTarget.level, 1);
    request.to = Vec3f();
    const auto partyTarget = mm8::makeCannonEventLaunch(request);
    EXPECT_EQ(partyTarget.targetPosition, request.partyEye);
    EXPECT_EQ(partyTarget.delta, request.partyEye - request.from);
    request.to = Vec3f(1, 0, 0);
    EXPECT_EQ(mm8::makeCannonEventLaunch(request).targetPosition, request.to); // No length<=1 party-target heuristic.
    request.to = request.from;
    const auto coincident = mm8::makeCannonEventLaunch(request);
    EXPECT_EQ(coincident.delta, Vec3f());
    EXPECT_EQ(coincident.distance, 1.0f);
}

UNIT_TEST(MM8CannonRules, NativeCoordinateConversionKeepsBothSigned32EndpointsAndFractionalPartyEye) {
    auto request = cannonRequest();
    request.from = Vec3i(INT_MIN, INT_MAX, INT_MIN).toFloat();
    request.to = Vec3i(INT_MAX, INT_MIN, INT_MAX).toFloat();
    const auto fullWidth = mm8::makeCannonEventLaunch(request);
    EXPECT_EQ(fullWidth.from, request.from);
    EXPECT_EQ(fullWidth.targetPosition, request.to);
    EXPECT_TRUE(std::isfinite(fullWidth.distance));
    EXPECT_GT(fullWidth.distance, 0.0f);
    request.to = Vec3f();
    const auto partyTarget = mm8::makeCannonEventLaunch(request);
    EXPECT_EQ(partyTarget.targetPosition, request.partyEye);
    request = cannonRequest();
    request.mastery = static_cast<Mastery>(256);
    EXPECT_EQ(mm8::makeCannonEventLaunch(request).mastery, MASTERY_NOVICE);
    for (int level : {0, 255}) {
        request.level = level;
        EXPECT_EQ(mm8::makeCannonEventLaunch(request).level, level);
    }
}

UNIT_TEST(MM8CannonRules, InvalidLaunchIdentitySourceTargetLevelAndVectorsRefuseBeforePublication) {
    auto request = cannonRequest();
    for (int spell : {-1, 0, 6, 133, 134, 135, 137, 392}) {
        request.nativeSpell = spell;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
    }
    request = cannonRequest();
    for (Pid source : {Pid(), Pid::sprite(999), Pid::actor(0), Pid::character(0)}) {
        request.source = source;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
    }
    request = cannonRequest();
    for (Pid target : {Pid::actor(0), Pid::sprite(1000), Pid::fromPacked(8)}) {
        request.target = target;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
    }
    request = cannonRequest();
    for (int level : {-1, 256, INT_MAX}) {
        request.level = level;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
    }
    for (float value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                        std::nextafter(2147483648.0f, std::numeric_limits<float>::infinity()),
                        std::nextafter(-2147483648.0f, -std::numeric_limits<float>::infinity()), 0.5f}) {
        request = cannonRequest();
        request.from.x = value;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
        request = cannonRequest();
        request.to.z = value;
        EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
    }
    request = cannonRequest();
    request.to = Vec3f();
    request.partyEye.y = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW((void)mm8::makeCannonEventLaunch(request), Exception);
}

UNIT_TEST(MM8CannonRules, EligibleImpactPassesActorsAndQueuesAreaDamageEvenWhen561IsAbsent) {
    for (bool hasImpact : {false, true}) {
        const auto actor = mm8::cannonImpactPlan(OBJECT_Actor, hasImpact);
        EXPECT_EQ(actor.action, mm8::CannonImpactAction::PassThrough);
        EXPECT_EQ(actor.objectId, 560);
        EXPECT_EQ(actor.areaRadius, 0);
        EXPECT_FALSE(actor.stopVelocityAndResetAge);
        for (ObjectType collision : {OBJECT_None, OBJECT_Door, OBJECT_Sprite, OBJECT_Character, OBJECT_Decoration, OBJECT_Face, OBJECT_Light}) {
            const auto world = mm8::cannonImpactPlan(collision, hasImpact);
            EXPECT_EQ(world.action, hasImpact ? mm8::CannonImpactAction::TransformAndQueueAreaDamage : mm8::CannonImpactAction::RemoveAndQueueAreaDamage);
            EXPECT_EQ(world.objectId, 561);
            EXPECT_EQ(world.areaRadius, 512);
            EXPECT_TRUE(world.stopVelocityAndResetAge);
        }
    }
    for (int invalid : {-1, 8, INT_MAX})
        EXPECT_THROW((void)mm8::cannonImpactPlan(static_cast<ObjectType>(invalid), false), Exception);
}

UNIT_TEST(MM8CannonRules, MasteryDiceUseExactlyLevelDrawsWithoutAnAdditiveBonus) {
    for (const auto [mastery, sides] : std::array<std::pair<Mastery, int>, 4>{{
        {MASTERY_NOVICE, 4}, {MASTERY_EXPERT, 6}, {MASTERY_MASTER, 8}, {MASTERY_GRANDMASTER, 10}}}) {
        for (bool upper : {false, true}) {
            CannonDraws random;
            random.upper = upper;
            EXPECT_EQ(mm8::rollCannonDamage(3, mastery, random), upper ? 3 * sides : 3);
            EXPECT_EQ(random.bounds, std::vector<int>(3, sides));
            random.bounds.clear();
            EXPECT_EQ(mm8::rollCannonDamage(0, mastery, random), 0);
            EXPECT_TRUE(random.bounds.empty());
        }
    }
    CannonDraws random;
    random.upper = true;
    EXPECT_EQ(mm8::rollCannonDamage(1, mm8::decodeCannonEventMastery(1), random), 6); // Authored raw1/level1 is 1d6.
    EXPECT_EQ(random.bounds, std::vector<int>{6});
    random.bounds.clear();
    EXPECT_EQ(mm8::rollCannonDamage(255, MASTERY_GRANDMASTER, random), 2550);
    EXPECT_EQ(random.bounds, std::vector<int>(255, 10));
}

UNIT_TEST(MM8CannonRules, InvalidDamageOperandsConsumeNoRandomDraws) {
    CannonDraws random;
    for (int level : {-1, 256, INT_MAX})
        EXPECT_THROW((void)mm8::rollCannonDamage(level, MASTERY_EXPERT, random), Exception);
    for (int mastery : {INT_MIN, -1, 0, 5, 256, INT_MAX})
        EXPECT_THROW((void)mm8::rollCannonDamage(0, static_cast<Mastery>(mastery), random), Exception);
    EXPECT_TRUE(random.bounds.empty());
}
