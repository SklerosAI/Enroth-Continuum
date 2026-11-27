#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Roster.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Join.h"

using Records = std::vector<std::vector<std::string>>;

static Records emptyRecords(int count) {
    Records result;
    for (int i = 0; i < count; i++) {
        std::vector<std::string> cells(125);
        cells[0] = std::to_string(i);
        cells[112] = std::to_string(400 + i);
        cells[124] = "X";
        result.push_back(cells);
    }
    return result;
}

static Blob makeRoster(const Records &records) {
    std::string text = "Title\r\n#\tName\r\n";
    for (const std::vector<std::string> &cells : records)
        text += join(cells, '\t') + "\r\n";
    return Blob::fromString(text);
}

UNIT_TEST(MM8Roster, ReadsRecordsAsMm8Does) {
    // MM8 reads 50 records by position, case-insensitively, and clamps where MM8-Rel.exe clamps.
    Records records = emptyRecords(51);
    std::vector<std::string> &cells = records[3];
    cells[1] = "Name";
    cells[2] = "LICH";
    cells[3] = "2000";
    cells[4] = "5";
    cells[5] = "6";
    cells[6] = "123456789012";
    cells[7] = "0";
    for (int i = 0; i < 7; i++)
        cells[8 + i] = std::to_string(i + 1);
    for (int i = 0; i < 6; i++)
        cells[15 + i] = std::to_string(i + 11);
    cells[21] = " 9 ";
    cells[22] = "G";
    cells[23] = "10";
    cells[22 + 2 * 5] = "N";
    cells[23 + 2 * 5] = "1";
    cells[22 + 2 * 23] = "e";
    cells[23 + 2 * 23] = "4";
    cells[22 + 2 * 30] = "E ";
    cells[23 + 2 * 30] = "2";
    cells[22 + 2 * 38] = "B";
    cells[23 + 2 * 38] = "";
    cells[100] = "12";
    cells[111] = "-1";
    cells[113] = "2078";
    cells[114] = "79";
    cells[116] = "3000";
    cells[123] = "\"A \"\"quoted\"\" text\"";
    records[4][2] = "Placeholder";
    records[50][1] = "Unread";
    records[50][3] = "x";

    std::vector<mm8::RosterCharacter> roster = mm8::parseRoster(makeRoster(records));
    ASSERT_EQ(roster.size(), 50u);
    const mm8::RosterCharacter &c = roster[3];
    EXPECT_EQ(c.name, "Name");
    EXPECT_EQ(c.classType, CLASS_MM8_LICH);
    EXPECT_EQ(c.birthYear, 1156);
    EXPECT_EQ(c.picture, 5);
    EXPECT_EQ(c.voice, 6);
    EXPECT_EQ(c.experience, 123456789012);
    EXPECT_EQ(c.level, 1);
    EXPECT_EQ(c.stats[ATTRIBUTE_ENDURANCE], 4);
    EXPECT_EQ(c.stats[ATTRIBUTE_SPEED], 5);
    EXPECT_EQ(c.stats[ATTRIBUTE_ACCURACY], 6);
    EXPECT_EQ(c.stats[ATTRIBUTE_LUCK], 7);
    EXPECT_EQ(c.resistances[ATTRIBUTE_RESIST_FIRE], 11);
    EXPECT_EQ(c.resistances[ATTRIBUTE_RESIST_BODY], 16);
    EXPECT_EQ(c.skillPoints, 9);
    EXPECT_EQ(c.skills[SKILL_STAFF], CombinedSkillValue(10, MASTERY_GRANDMASTER));
    EXPECT_EQ(c.skills[SKILL_BOW], CombinedSkillValue(1, MASTERY_NOVICE));
    EXPECT_EQ(c.skills[SKILL_DRAGON_ABILITY], CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(c.skills[SKILL_REGENERATION], CombinedSkillValue(2, MASTERY_NOVICE));
    EXPECT_EQ(c.skills[SKILL_LEARNING], CombinedSkillValue::none());
    EXPECT_EQ(c.skills[SKILL_SWORD], CombinedSkillValue::none());
    EXPECT_EQ(c.spellCounts[0], 11);
    EXPECT_EQ(c.spellCounts[11], 0);
    EXPECT_EQ(c.questBit, 403);
    ASSERT_EQ(c.items.size(), 2u);
    EXPECT_EQ(c.items[0].item, 78);
    EXPECT_EQ(c.items[0].treasureLevel, ITEM_TREASURE_LEVEL_2);
    EXPECT_EQ(c.items[1].item, 79);
    EXPECT_EQ(c.items[1].treasureLevel, ITEM_TREASURE_LEVEL_1);
    EXPECT_EQ(c.biography, "A \"quoted\" text");
    EXPECT_EQ(roster[4].classType, CLASS_MM8_NECROMANCER);
}

UNIT_TEST(MM8Roster, RefusesMalformedRecords) {
    // A roster record MM8 couldn't load as written is refused rather than read as something else.
    EXPECT_NO_THROW(mm8::parseRoster(makeRoster(emptyRecords(50))));
    EXPECT_THROW(mm8::parseRoster(makeRoster(emptyRecords(49))), Exception);

    auto refused = [](auto mutate) {
        Records records = emptyRecords(50);
        mutate(records[7]);
        try {
            (void) mm8::parseRoster(makeRoster(records));
        } catch (const Exception &) {
            return true;
        }
        return false;
    };
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells.resize(123); }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[0] = "8"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[8] = "ten"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[6] = "5x"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[22] = "E"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[23] = "64"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[23] = "-1"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[112] = "400"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[113] = "7001"; }));
    EXPECT_TRUE(refused([](std::vector<std::string> &cells) { cells[113] = "-5"; }));
    EXPECT_FALSE(refused([](std::vector<std::string> &cells) { cells[22] = "B"; }));
    EXPECT_FALSE(refused([](std::vector<std::string> &cells) { cells[113] = "6802"; }));
}

UNIT_TEST(MM8Roster, OwnedTable) {
    // MM8's roster.txt reads into 50 characters, record n at roster index n.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::vector<mm8::RosterCharacter> roster = mm8::parseRoster(data->textData("roster.txt"));
    ASSERT_EQ(roster.size(), 50u);
    for (int i = 0; i < 50; i++)
        EXPECT_EQ(roster[i].questBit, 400 + i);

    EXPECT_EQ(roster[0].classType, CLASS_MM8_NECROMANCER); // Its class cell names no class.
    EXPECT_EQ(roster[0].level, 1);
    EXPECT_TRUE(roster[0].items.empty());
    EXPECT_FALSE(roster[0].biography.empty());

    EXPECT_EQ(roster[1].stats[ATTRIBUTE_SPEED], 16);
    EXPECT_EQ(roster[1].stats[ATTRIBUTE_ACCURACY], 15);
    EXPECT_EQ(roster[1].spellCounts[8], 3);

    EXPECT_EQ(roster[4].classType, CLASS_MM8_TROLL);
    EXPECT_EQ(roster[4].skills[SKILL_STAFF], CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(roster[4].skills[SKILL_BOW], CombinedSkillValue(1, MASTERY_NOVICE));
    ASSERT_EQ(roster[4].items.size(), 10u);
    EXPECT_EQ(roster[4].items[0].item, 78);
    EXPECT_EQ(roster[4].items[0].treasureLevel, ITEM_TREASURE_LEVEL_2);

    EXPECT_EQ(roster[5].skills[SKILL_PLATE], CombinedSkillValue(1, MASTERY_NOVICE));
    EXPECT_EQ(roster[7].resistances[ATTRIBUTE_RESIST_AIR], 5);
    EXPECT_EQ(roster[7].resistances[ATTRIBUTE_RESIST_BODY], 10);

    EXPECT_EQ(roster[17].classType, CLASS_MM8_LICH);
    EXPECT_EQ(roster[17].birthYear, 1156);

    EXPECT_EQ(roster[24].classType, CLASS_MM8_GREAT_WYRM);
    EXPECT_EQ(roster[24].skills[SKILL_DRAGON_ABILITY], CombinedSkillValue(9, MASTERY_MASTER));
    EXPECT_EQ(roster[24].skills[SKILL_REGENERATION], CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(roster[24].spellCounts[11], 3);

    EXPECT_EQ(roster[25].skills[SKILL_FIRE], CombinedSkillValue(10, MASTERY_GRANDMASTER));
    EXPECT_EQ(roster[25].spellCounts[0], 11);
    EXPECT_EQ(roster[29].items[0].item, 39);
    EXPECT_EQ(roster[29].items[0].treasureLevel, ITEM_TREASURE_LEVEL_4);
    EXPECT_EQ(roster[49].classType, CLASS_MM8_DRAGON);
}
