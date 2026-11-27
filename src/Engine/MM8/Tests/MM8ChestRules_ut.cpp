#include <string>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8ChestRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8ChestRules, NativeRangesAndMalformedTables) {
    std::string bytes(0x1000, '\0');
    constexpr int offset = 0xC7E;
    for (int i = 7; i < 56; ++i) {
        bytes[offset + i * 2] = 1;
        bytes[offset + i * 2 + 1] = 2;
    }
    const auto exe = [&] {
        return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, 0x4F9000,
                                               Blob::fromString(bytes), bytes.size()));
    };
    auto ranges = mm8::decodeChestTreasureRanges(exe());
    EXPECT_EQ(ranges[0][0].front(), 1);
    EXPECT_EQ(ranges[0][0].back(), 2);
    EXPECT_EQ(ranges[6][6].front(), 1);
    EXPECT_EQ(ranges[6][6].back(), 2);
    bytes[offset + 14] = 0;
    EXPECT_THROW(mm8::decodeChestTreasureRanges(exe()), Exception);
    bytes[offset + 14] = 3;
    EXPECT_THROW(mm8::decodeChestTreasureRanges(exe()), Exception);
    bytes[offset + 14] = 1;
    bytes[offset + 15] = 8;
    EXPECT_THROW(mm8::decodeChestTreasureRanges(exe()), Exception);
    EXPECT_THROW(mm8::chestTreasureRange(0, 0), Exception);
    EXPECT_THROW(mm8::chestTreasureRange(-8, 0), Exception);
    EXPECT_THROW(mm8::chestTreasureRange(-1, 7), Exception);
}

UNIT_TEST(MM8ChestRules, OwnedExecutableHasBoundedTreasureRanges) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto ranges = mm8::decodeChestTreasureRanges(mm8::Executable(data->read("mm8-rel.exe")));
    for (const auto &row : ranges)
        for (const auto &range : row) {
            EXPECT_GE(range.front(), 1);
            EXPECT_LE(range.back(), 7);
            EXPECT_LE(range.front(), range.back());
        }
    EXPECT_EQ(ranges[6][6].front(), 7);
    EXPECT_EQ(ranges[6][6].back(), 7);
}
