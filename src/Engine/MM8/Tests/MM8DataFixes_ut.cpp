#include <string>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8DataFixes.h"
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
