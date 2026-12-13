#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8SpellAim.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8SpellAim, NativeOccupiedOffsetsAreIndependentOfTheLegacyPidAndLaunchTables) {
    const Vec3f position(100, 200, 300);
    // Independent GOG4044AF branch destinations, not derived from the production lookup table.
    const std::array<Vec3f, 5> expected = {{{100, 200, 364}, {100, 224, 364}, {100, 208, 364}, {100, 192, 364}, {100, 176, 364}}};
    for (int slot = 0; slot < 5; ++slot) {
        const auto actual = mm8::spellAimOrigin(position, 193, 0, slot);
        EXPECT_FLOAT_EQ(actual.x, expected[slot].x);
        EXPECT_FLOAT_EQ(actual.y, expected[slot].y);
        EXPECT_FLOAT_EQ(actual.z, expected[slot].z); // Native integer division, not193/3.0.
    }
}

UNIT_TEST(MM8SpellAim, QuarterTurnAndCallerSelectedHeightPreserveTheNativeConvention) {
    const std::array<float, 5> expectedX = {100, 76, 92, 108, 124};
    for (int slot = 0; slot < 5; ++slot) {
        const auto actual = mm8::spellAimOrigin({100, 200, 300}, 288, 512, slot);
        EXPECT_FLOAT_EQ(actual.x, expectedX[slot]);
        EXPECT_NEAR(actual.y, 200, 0.0001f);
        EXPECT_FLOAT_EQ(actual.z, 396); // Existing half-height owner supplies288 before the native third.
    }
    EXPECT_THROW(mm8::spellAimOrigin({}, 192, 0, -1), Exception);
    EXPECT_THROW(mm8::spellAimOrigin({}, 192, 0, 5), Exception); // A one-based fifth slot must not silently alias center.
    EXPECT_THROW(mm8::spellAimOrigin({}, 192, 0, 49), Exception); // Retained identity is never an occupied index.
}
