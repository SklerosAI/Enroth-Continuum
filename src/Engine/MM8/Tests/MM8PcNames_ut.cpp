#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8PcNames.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

UNIT_TEST(MM8PcNames, ReadsColumnsAsMm8Does) {
    // Each pcnames.txt column ends at its first blank cell or "*end", and MM8 picks a column by class family and sex.
    const std::string text =
        "h0\th1\th2\th3\th4\th5\th6\th7\th8\r\n"
        "a0\ta1\ta2\ta3\ta4\ta5\ta6\ta7\t*end\r\n"
        "b0\t*END\tb2\t\tb4\tb5\tb6\tb7\t*end\r\n"
        "c0\tc1\t*end\t\t\tc5\tc6\t\"c7\"\t*end\r\n"
        "*end\t\t\t\t\t\t\t\t*end\r\n";
    mm8::PcNames names = mm8::parsePcNames(Blob::fromString(text));
    EXPECT_EQ(names.columns[0], (std::vector<std::string>{"a0", "b0", "c0"}));
    EXPECT_EQ(names.columns[1], (std::vector<std::string>{"a1"}));
    EXPECT_EQ(names.columns[2], (std::vector<std::string>{"a2", "b2"}));
    EXPECT_EQ(names.columns[3], (std::vector<std::string>{"a3"}));
    EXPECT_EQ(names.columns[7], (std::vector<std::string>{"a7", "b7", "c7"}));

    EXPECT_EQ(&names.names(CLASS_MM8_NECROMANCER, SEX_MALE), &names.columns[6]);
    EXPECT_EQ(&names.names(CLASS_MM8_NOSFERATU, SEX_FEMALE), &names.columns[5]);
    EXPECT_EQ(&names.names(CLASS_MM8_CLERIC, SEX_MALE), &names.columns[0]);
    EXPECT_EQ(&names.names(CLASS_MM8_CHAMPION, SEX_FEMALE), &names.columns[1]);
    EXPECT_EQ(&names.names(CLASS_MM8_PATRIARCH, SEX_MALE), &names.columns[2]);
    EXPECT_EQ(&names.names(CLASS_MM8_DARK_ELF, SEX_FEMALE), &names.columns[3]);
    EXPECT_EQ(&names.names(CLASS_MM8_WAR_TROLL, SEX_FEMALE), &names.columns[4]);
    EXPECT_EQ(&names.names(CLASS_MM8_MINOTAUR, SEX_MALE), &names.columns[4]);
    EXPECT_EQ(&names.names(CLASS_MM8_GREAT_WYRM, SEX_FEMALE), &names.columns[7]);
    EXPECT_THROW((void) names.names(CLASS_KNIGHT, SEX_MALE), Exception);
}

UNIT_TEST(MM8PcNames, RefusesMalformedTable) {
    // A pcnames.txt column with no names, or a row too short for a column still being read, is refused.
    EXPECT_THROW(mm8::parsePcNames(Blob::fromString("h\th\th\th\th\th\th\th\r\na\ta\ta\ta\t\ta\ta\ta\r\n")), Exception);
    EXPECT_THROW(mm8::parsePcNames(Blob::fromString("h\th\th\th\th\th\th\th\r\na\ta\ta\ta\ta\ta\ta\r\n")), Exception);
    EXPECT_NO_THROW(mm8::parsePcNames(Blob::fromString("h\th\th\th\th\th\th\th\r\na\ta\ta\ta\ta\ta\ta\ta\r\n")));
}

UNIT_TEST(MM8PcNames, OwnedTable) {
    // MM8's pcnames.txt holds names in eight columns of different lengths.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    mm8::PcNames names = mm8::parsePcNames(data->textData("pcnames.txt"));
    EXPECT_EQ(names.columns[0].size(), 537u);
    EXPECT_EQ(names.columns[1].size(), 106u);
    EXPECT_EQ(names.columns[2].size(), 49u);
    EXPECT_EQ(names.columns[3].size(), 106u);
    EXPECT_EQ(names.columns[4].size(), 64u);
    EXPECT_EQ(names.columns[5].size(), 113u);
    EXPECT_EQ(names.columns[6].size(), 49u);
    EXPECT_EQ(names.columns[7].size(), 49u);
    EXPECT_EQ(names.names(CLASS_MM8_VAMPIRE, SEX_FEMALE).size(), 113u);
}
