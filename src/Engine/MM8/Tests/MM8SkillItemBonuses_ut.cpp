#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8SkillItemBonuses.h"

UNIT_TEST(MM8SkillItemBonuses, StandardSkillDomainAndNative517AreIndependentOfBowAndForeignArtifacts) {
    EXPECT_EQ(mm8::standardSkillItemAttribute(ATTRIBUTE_SKILL_TRAP_DISARM), SKILL_TRAP_DISARM);
    EXPECT_EQ(mm8::standardSkillItemAttribute(ATTRIBUTE_SKILL_ARMSMASTER), SKILL_ARMSMASTER);
    EXPECT_FALSE(mm8::standardSkillItemAttribute(ATTRIBUTE_MIGHT));
    EXPECT_FALSE(mm8::standardSkillItemAttribute(ATTRIBUTE_SKILL_BOW));
    EXPECT_EQ(mm8::native517SkillBonus(static_cast<ItemId>(517), ATTRIBUTE_SKILL_TRAP_DISARM), 8);
    EXPECT_EQ(mm8::native517SkillBonus(static_cast<ItemId>(517), ATTRIBUTE_SKILL_ARMSMASTER), 8);
    EXPECT_EQ(mm8::native517SkillBonus(static_cast<ItemId>(517), ATTRIBUTE_SKILL_BOW), 0);
    EXPECT_EQ(mm8::native517SkillBonus(ITEM_ARTIFACT_WALLACE, ATTRIBUTE_SKILL_ARMSMASTER), 0);
}

UNIT_TEST(MM8SkillItemBonuses, NativeOrderedMaximumAndGrayFaceIndependentArtifactDeltaAreDistinct) {
    for (bool correction : {false, true}) {
        mm8::SkillItemBonusPool pool;
        pool.addArtifact(8, correction); // Native gauntlets slot precedes rings.
        pool.addOrdinary(10);
        pool.addOrdinary(6);
        EXPECT_EQ(pool.total(), correction ? 18 : 10);
        mm8::SkillItemBonusPool reverse;
        reverse.addOrdinary(10);
        reverse.addOrdinary(6);
        reverse.addArtifact(8, correction);
        EXPECT_EQ(reverse.total(), 18); // Native artifact-last behavior, not an unordered max approximation.
        mm8::SkillItemBonusPool ordinary;
        ordinary.addOrdinary(10);
        ordinary.addOrdinary(6);
        EXPECT_EQ(ordinary.total(), 10);
    }
}
