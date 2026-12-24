#include <cstdint>
#include <limits>

#include "Testing/Unit/UnitTest.h"

#include "Library/Geometry/Vec.h"

UNIT_TEST(Vec, IntegerLengthOfMapSizedOffsets) {
    // Integer squared lengths of offsets past about 46000 units overflowed int, so far points read as near.
    EXPECT_EQ(Vec3i(33000, 33000, 0).lengthSqr(), int64_t(2178000000));
    EXPECT_EQ(Vec3i(33000, 33000, 0).length(), 46669);
    EXPECT_EQ(Vec3i(46400, 46400, 0).length(), 65619);
    EXPECT_EQ(Vec3i(-46400, 46400, 500).length(), 65621);
    EXPECT_EQ(Vec2i(46400, -46400).length(), 65619);
    EXPECT_EQ(Vec3s(-32768, -32768, -32768).lengthSqr(), int64_t(3) * 32768 * 32768);
    EXPECT_EQ(Vec3i(3, 4, 0).length(), 5);
    EXPECT_EQ(Vec2i(-3, 4).lengthSqr(), 25);
}

UNIT_TEST(Vec, IntegerLengthOfExtremeComponents) {
    // Squared lengths of vectors with INT32_MIN components overflowed int64_t, and lengths past the component type's
    // range didn't fit back into it.
    constexpr int32_t min = std::numeric_limits<int32_t>::min();
    EXPECT_EQ(Vec2i(min, min).lengthSqr(), std::numeric_limits<int64_t>::max());
    EXPECT_EQ(Vec3i(min, min, min).lengthSqr(), std::numeric_limits<int64_t>::max());
    EXPECT_EQ(Vec2i(min, 0).lengthSqr(), int64_t(1) << 62);
    EXPECT_EQ(Vec2i(min, min).length(), std::numeric_limits<int32_t>::max());
    EXPECT_EQ(Vec3s(-32768, -32768, -32768).length(), std::numeric_limits<int16_t>::max());
    EXPECT_EQ(Vec3s(-20000, 0, 0).length(), 20000);
}
