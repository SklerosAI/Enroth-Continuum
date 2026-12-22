#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8DataFixes.h"
#include "Library/Image/Image.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Sha256.h"

UNIT_TEST(MM8DataFixes, UnrecognizedAndForeignDataAreNeverReplaced) {
    const std::string unknown(45579, 'x');
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        EXPECT_FALSE(mm8::patchedDataFile(title, "global.evt", unknown, true, true));
        EXPECT_FALSE(mm8::patchedDataFile(title, "dmonlist.bin", unknown, true, true));
    }
}

UNIT_TEST(MM8DataFixes, RecognizedRadiusOutputMatchesTheIndependentOfficialPatchExactly) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("dmonlist.bin").str());
    const auto fixed = mm8::patchedDataFile(GameTitle::MM8, "dmonlist.bin", original, true, false);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(sha256(*fixed), "acff48197036015da87eab787cd8a63677cb6869e25cdf257ebadbcd7f536d44");
    EXPECT_EQ(fixed->size(), original.size());
    size_t differences = 0;
    for (size_t i = 0; i < original.size(); ++i)
        differences += original[i] != (*fixed)[i];
    EXPECT_EQ(differences, 3);
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "dmonlist.bin", original, false, true));
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "dmonlist.bin", *fixed, true, true));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(mm8::patchedDataFile(title, "dmonlist.bin", original, true, true));
    std::string changed(original);
    changed.back() ^= 1;
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "dmonlist.bin", changed, true, true));
}

UNIT_TEST(MM8DataFixes, TrashCorrectionChangesOnlyTheSeventeenAuditedOperands) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("global.evt").str());
    const auto fixed = mm8::patchedDataFile(GameTitle::MM8, "global.evt", original, false, true);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(original.size(), fixed->size());
    EXPECT_EQ(sha256(*fixed), "b3962c54e66a22c1770d2ba2009b74be81882a60a548a10d7d8bf579182f9f13");
    size_t checks = 0;
    size_t messages = 0;
    for (size_t i = 0; i < original.size(); ++i) {
        if (original[i] == (*fixed)[i])
            continue;
        if (static_cast<unsigned char>(original[i]) == 94 && static_cast<unsigned char>((*fixed)[i]) == 97)
            checks++;
        else if ((static_cast<unsigned char>(original[i]) == (727 & 255) ||
                  static_cast<unsigned char>(original[i]) == (728 & 255)) &&
                 static_cast<unsigned char>((*fixed)[i]) == (726 & 255))
            messages++;
        else
            ADD_FAILURE() << "Unexpected operand change at " << i;
    }
    EXPECT_EQ(checks, 11);
    EXPECT_EQ(messages, 6);
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "global.evt", original, true, false));
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "global.evt", *fixed, true, true));
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "out02.evt", original, true, true));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(mm8::patchedDataFile(title, "global.evt", original, true, true));
    std::string changed(original);
    changed.back() ^= 1;
    EXPECT_FALSE(mm8::patchedDataFile(GameTitle::MM8, "global.evt", changed, true, true));
}

UNIT_TEST(MM8DataFixes, EdgeFrameTakesTheColourOneStepInward) {
    // The voltylX bitmap drew a black frame around every tile.
    constexpr uint8_t B = 255;
    const uint8_t before[] = {
        B, B, B, B, 9,
        B, 1, 2, 3, B,
        8, 4, B, 5, B,
        B, 6, 7, B, B,
        B, B, 0, B, B,
    };
    const uint8_t after[] = {
        1, 1, 2, 3, 9,
        1, 1, 2, 3, 3,
        8, 4, B, 5, 5,
        6, 6, 7, B, B,
        6, 6, 0, B, B,
    };
    GrayscaleImage image = GrayscaleImage::copy(before, 5, 5);
    mm8::removeEdgeFrame(&image, B);
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++)
            EXPECT_EQ(image[y][x], after[y * 5 + x]) << "at " << x << ", " << y;
}

UNIT_TEST(MM8DataFixes, VoltylBorderLeavesUnrecognizedDataAlone) {
    // Only the exact original voltylX entry loses its frame. Other bytes, names and titles stay as supplied.
    const std::string unknown(16155, 'x');
    const GrayscaleImage framed = GrayscaleImage::solid(255, 128, 128);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        GrayscaleImage image = GrayscaleImage::copy(framed);
        EXPECT_FALSE(mm8::fixVoltylBorder(title, "voltylX", unknown, &image));
        EXPECT_TRUE(std::ranges::equal(image.pixels(), framed.pixels()));
    }
}

UNIT_TEST(MM8DataFixes, VoltylBorderRecognizesTheOriginalBitmap) {
    // The original voltylX bitmap drew a black frame around every tile.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const Blob entry = bitmaps.read("voltylx");
    const LodImage original = lod::decodeImage(entry);

    GrayscaleImage fixed = GrayscaleImage::copy(original.image);
    ASSERT_TRUE(mm8::fixVoltylBorder(GameTitle::MM8, "VOLTYLX", entry.str(), &fixed));
    size_t changed = 0;
    size_t black = 0;
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            const bool edge = x == 0 || x == 127 || y == 0 || y == 127;
            if (fixed[y][x] != original.image[y][x]) {
                EXPECT_TRUE(edge) << "at " << x << ", " << y;
                changed++;
            }
            black += edge && fixed[y][x] == 255;
        }
    }
    EXPECT_EQ(changed, 442);
    EXPECT_EQ(black, 46);

    GrayscaleImage untouched = GrayscaleImage::copy(original.image);
    EXPECT_FALSE(mm8::fixVoltylBorder(GameTitle::MM8, "voltyl", entry.str(), &untouched));
    EXPECT_FALSE(mm8::fixVoltylBorder(GameTitle::MM7, "voltylX", entry.str(), &untouched));
    std::string changedEntry(entry.str());
    changedEntry.back() ^= 1;
    EXPECT_FALSE(mm8::fixVoltylBorder(GameTitle::MM8, "voltylX", changedEntry, &untouched));
    EXPECT_TRUE(std::ranges::equal(untouched.pixels(), original.image.pixels()));
}

UNIT_TEST(MM8DataFixes, ScoreBackgroundFringeBecomesIndexZero) {
    // The scoreBG icon drew a pale fringe along the right edge of the food basket.
    constexpr int width = 170;
    constexpr int height = 23;
    const std::array<std::pair<int, int>, 15> fringe = {{
        {39, 11}, {38, 12}, {39, 12}, {37, 13}, {38, 13}, {36, 14}, {37, 14}, {35, 15},
        {36, 15}, {34, 16}, {35, 16}, {33, 17}, {34, 17}, {32, 18}, {33, 18}
    }};
    GrayscaleImage before = GrayscaleImage::uninitialized(width, height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            before[y][x] = 1 + (x + y * width) % 255;
    GrayscaleImage image = GrayscaleImage::copy(before);
    mm8::removeScoreBackgroundFringe(&image);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const bool cleared = std::ranges::contains(fringe, std::pair(x, y));
            EXPECT_EQ(image[y][x], cleared ? 0 : before[y][x]) << "at " << x << ", " << y;
        }
    }
}

UNIT_TEST(MM8DataFixes, ScoreBackgroundLeavesUnrecognizedDataAlone) {
    // Only the exact original scoreBG entry loses its fringe. Other bytes, names and titles stay as supplied.
    const std::string unknown(2162, 'x');
    const GrayscaleImage opaque = GrayscaleImage::solid(9, 170, 23);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        GrayscaleImage image = GrayscaleImage::copy(opaque);
        EXPECT_FALSE(mm8::fixScoreBackground(title, "scoreBG", unknown, &image));
        EXPECT_TRUE(std::ranges::equal(image.pixels(), opaque.pixels()));
    }
}

UNIT_TEST(MM8DataFixes, ScoreBackgroundRecognizesTheOriginalIcon) {
    // The original scoreBG icon drew a pale fringe along the right edge of the food basket.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader icons;
    icons.open(data->read("data/icons.lod"));
    const Blob entry = icons.read("scorebg");
    const LodImage original = lod::decodeImage(entry);
    ASSERT_TRUE(original.zeroIsTransparent);

    GrayscaleImage fixed = GrayscaleImage::copy(original.image);
    ASSERT_TRUE(mm8::fixScoreBackground(GameTitle::MM8, "SCOREBG", entry.str(), &fixed));
    size_t changed = 0;
    size_t transparent = 0;
    for (int y = 0; y < 23; y++) {
        for (int x = 0; x < 170; x++) {
            if (fixed[y][x] != original.image[y][x]) {
                EXPECT_TRUE(x >= 32 && x <= 39 && y >= 11 && y <= 18) << "at " << x << ", " << y;
                EXPECT_EQ(fixed[y][x], 0) << "at " << x << ", " << y;
                changed++;
            }
            transparent += fixed[y][x] == 0;
        }
    }
    EXPECT_EQ(changed, 15);
    EXPECT_EQ(transparent, 2674);

    GrayscaleImage untouched = GrayscaleImage::copy(original.image);
    EXPECT_FALSE(mm8::fixScoreBackground(GameTitle::MM8, "topbar", entry.str(), &untouched));
    EXPECT_FALSE(mm8::fixScoreBackground(GameTitle::MM7, "scoreBG", entry.str(), &untouched));
    std::string changedEntry(entry.str());
    changedEntry.back() ^= 1;
    EXPECT_FALSE(mm8::fixScoreBackground(GameTitle::MM8, "scoreBG", changedEntry, &untouched));
    EXPECT_TRUE(std::ranges::equal(untouched.pixels(), original.image.pixels()));
}
