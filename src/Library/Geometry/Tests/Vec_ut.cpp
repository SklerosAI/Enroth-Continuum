#include <cstdint>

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
