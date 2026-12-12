#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8ArtifactEffects.h"

UNIT_TEST(MM8ArtifactEffects, OriginalTypedRulesAndGrayFaceEndpointsAreIndependent) {
    // Independently transcribed GOG438421..43849B, not MM7's artifact identities.
    struct Expected { int id; DamageType nativeType; int minimum; int bound; bool drain; };
    const std::array<Expected, 10> expected = {{{500, DAMAGE_LIGHT, 10, 10, false},
        {501, DAMAGE_DARK, 10, 10, false}, {504, DAMAGE_FIRE, 6, 6, false}, {505, DAMAGE_FIRE, 10, 10, false},
        {507, DAMAGE_BODY, 10, 10, false}, {508, DAMAGE_BODY, 10, 0, true}, {510, DAMAGE_BODY, 10, 10, false},
        {525, DAMAGE_FIRE, 10, 10, false}, {527, DAMAGE_FIRE, 0, 0, true}, {529, DAMAGE_AIR, 4, 6, false}}};
    for (const auto &row : expected)
        for (bool ranges : {false, true})
            for (bool elderaxe : {false, true}) {
                SCOPED_TRACE(row.id);
                const auto rule = mm8::artifactDamageRule(static_cast<ItemId>(row.id), ranges, elderaxe);
                ASSERT_TRUE(rule);
                EXPECT_EQ(rule->type, row.id == 504 && elderaxe ? DAMAGE_WATER : row.nativeType);
                EXPECT_EQ(rule->minimum, row.minimum);
                EXPECT_EQ(rule->randomBound, row.bound + (ranges && row.bound ? 1 : 0));
                EXPECT_EQ(rule->drainsHealth, row.drain);
            }
    for (int id : {0, 1, 499, 502, 503, 506, 509, 511, 512, 517, 518, 522, 526, 528, 530, 542, 543})
        EXPECT_FALSE(mm8::artifactDamageRule(static_cast<ItemId>(id), true, true));
}

UNIT_TEST(MM8ArtifactEffects, NativeSwiftBelongsToSelectedWeaponIdsAndExcludesMm7PuckAlias) {
    for (int id = 1; id <= 542; ++id) {
        const bool native = id == 504 || id == 506 || id == 512 || id == 515 || id == 518 || id == 532;
        EXPECT_EQ(mm8::weaponHasNativeSwift(static_cast<ItemId>(id)), native) << id;
    }
}
