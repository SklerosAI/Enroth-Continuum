#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Roster.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Skills.h"

UNIT_TEST(MM8RosterRules, OwnedRosterSpells) {
    // Every roster character but the protagonist started with no spells, because nothing read roster.txt's spell counts.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const std::vector<mm8::RosterCharacter> roster = mm8::parseRoster(data->textData("roster.txt"));
    EXPECT_EQ(mm8::rosterSpells(roster[1]), std::vector<int>({1, 2, 12, 13, 89, 90, 91})); // Devlin Arcanus.
    EXPECT_EQ(mm8::rosterSpellbookSchool(roster[1]), 0);
    EXPECT_EQ(mm8::rosterSpells(roster[2]), std::vector<int>({45, 46, 47, 56, 57, 67, 68, 69, 78})); // Fredrick Talimere.
    EXPECT_EQ(mm8::rosterSpellbookSchool(roster[2]), 4);
    EXPECT_TRUE(mm8::rosterSpells(roster[3]).empty()); // Simon Templar.
    EXPECT_EQ(mm8::rosterSpellbookSchool(roster[3]), std::nullopt);
    EXPECT_EQ(mm8::rosterSpells(roster[6]), std::vector<int>({1, 12, 23, 34, 100})); // Rohani Oscleton knows Fire Bolt without Fire Magic.
    EXPECT_EQ(mm8::rosterSpellbookSchool(roster[6]), 1);
    EXPECT_EQ(mm8::rosterSpells(roster[24]), std::vector<int>({122, 123, 124})); // Brimstone.
    EXPECT_EQ(mm8::rosterSpellbookSchool(roster[24]), 11);
}

UNIT_TEST(MM8RosterRules, WearCheck) {
    // MM8 keeps helms and boots off Minotaurs, weapons, armor and wands off Dragons, and eight artifacts to one class.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const std::vector<mm8::RosterCharacter> roster = mm8::parseRoster(data->textData("roster.txt"));
    const mm8::RosterCharacter &simon = roster[3];
    const mm8::RosterCharacter &arius = roster[5];
    const mm8::RosterCharacter &ithilgore = roster[8];
    EXPECT_TRUE(mm8::canWear(simon.picture, simon.classType, ITEM_TYPE_HELMET, 110));
    EXPECT_FALSE(mm8::canWear(arius.picture, arius.classType, ITEM_TYPE_HELMET, 110));
    EXPECT_FALSE(mm8::canWear(arius.picture, arius.classType, ITEM_TYPE_BOOTS, 132));
    EXPECT_TRUE(mm8::canWear(arius.picture, arius.classType, ITEM_TYPE_ARMOUR, 89));
    EXPECT_FALSE(mm8::canWear(ithilgore.picture, ithilgore.classType, ITEM_TYPE_ARMOUR, 89));
    EXPECT_FALSE(mm8::canWear(ithilgore.picture, ithilgore.classType, ITEM_TYPE_WAND, 170));
    EXPECT_TRUE(mm8::canWear(ithilgore.picture, ithilgore.classType, ITEM_TYPE_RING, 138));
    EXPECT_TRUE(mm8::canWear(ithilgore.picture, ithilgore.classType, ITEM_TYPE_AMULET, 148));

    EXPECT_TRUE(mm8::canWear(arius.picture, arius.classType, ITEM_TYPE_TWO_HANDED, 504));
    EXPECT_FALSE(mm8::canWear(simon.picture, simon.classType, ITEM_TYPE_TWO_HANDED, 504));
    EXPECT_FALSE(mm8::canWear(roster[1].picture, CLASS_MM8_NECROMANCER, ITEM_TYPE_SINGLE_HANDED, 521)); // Lich only.
    EXPECT_TRUE(mm8::canWear(roster[1].picture, CLASS_MM8_LICH, ITEM_TYPE_SINGLE_HANDED, 521));
    EXPECT_TRUE(mm8::canWear(roster[1].picture, CLASS_MM8_NECROMANCER, ITEM_TYPE_SINGLE_HANDED, 529));

    EXPECT_EQ(mm8::equipSlot(ITEM_TYPE_SHIELD), ITEM_SLOT_OFF_HAND);
    EXPECT_EQ(mm8::equipSlot(ITEM_TYPE_WAND), ITEM_SLOT_MAIN_HAND);
    EXPECT_EQ(mm8::equipSlot(ITEM_TYPE_AMULET), ITEM_SLOT_AMULET);
    EXPECT_EQ(mm8::equipSlot(ITEM_TYPE_RING), ITEM_SLOT_RING1);
    EXPECT_EQ(mm8::equipSlot(ITEM_TYPE_POTION), std::nullopt);
}

UNIT_TEST(MM8RosterRules, OwnedFourAuthoredDragonLoadoutsKeepTheirIndependentFields) {
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    struct ExpectedSkill {
        int native;
        int rank;
        Mastery mastery;
    };
    struct InitialDragon {
        int roster;
        Class clazz;
        int level;
        int face;
        int voice;
        int receipt;
        std::vector<ExpectedSkill> skills;
        std::array<int, 10> itemIds;
        std::array<int, 10> treasureLevels;
        std::vector<int> knownSpells;
    };
    // Independent numeric original roster8/16/24/32 literals. Empty Dragon placeholders are not starting loadouts.
    const std::array<InitialDragon, 4> expected = {{
        {8, CLASS_MM8_DRAGON, 5, 24, 24, 408,
         {{23, 2, MASTERY_NOVICE}, {24, 1, MASTERY_NOVICE}, {25, 1, MASTERY_NOVICE}, {27, 1, MASTERY_NOVICE}, {28, 1, MASTERY_NOVICE}, {29, 2,
             MASTERY_NOVICE}, {30, 2, MASTERY_NOVICE}, {34, 1, MASTERY_NOVICE}, {37, 2, MASTERY_NOVICE}, {38, 2, MASTERY_NOVICE}},
         {138, 139, 140, 148, 180, 181, 182, 229, 225, 226}, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, {122}},
        {16, CLASS_MM8_DRAGON, 15, 25, 25, 416,
         {{23, 4, MASTERY_EXPERT}, {24, 4, MASTERY_EXPERT}, {25, 4, MASTERY_EXPERT}, {27, 4, MASTERY_EXPERT}, {28, 4, MASTERY_EXPERT}, {29, 4,
             MASTERY_EXPERT}, {30, 4, MASTERY_EXPERT}, {37, 3, MASTERY_NOVICE}, {38, 3, MASTERY_NOVICE}},
         {138, 139, 140, 148, 180, 181, 182, 229, 225, 226}, {2, 2, 2, 2, 1, 1, 1, 1, 1, 1}, {122, 123}},
        {24, CLASS_MM8_GREAT_WYRM, 30, 24, 24, 424,
         {{23, 9, MASTERY_MASTER}, {24, 8, MASTERY_MASTER}, {25, 7, MASTERY_EXPERT}, {27, 8, MASTERY_MASTER}, {28, 7, MASTERY_MASTER}, {29, 10,
             MASTERY_GRANDMASTER}, {30, 4, MASTERY_EXPERT}, {37, 7, MASTERY_MASTER}, {38, 10, MASTERY_GRANDMASTER}},
         {143, 142, 148, 142, 231, 234, 258, 259, 260, 261}, {3, 3, 3, 3, 1, 1, 1, 1, 1, 1}, {122, 123, 124}},
        {32, CLASS_MM8_GREAT_WYRM, 50, 25, 25, 432,
         {{23, 11, MASTERY_GRANDMASTER}, {24, 10, MASTERY_MASTER}, {25, 10, MASTERY_EXPERT}, {27, 9, MASTERY_MASTER}, {28, 9, MASTERY_MASTER}, {29,
             11, MASTERY_GRANDMASTER}, {30, 9, MASTERY_EXPERT}, {34, 10, MASTERY_MASTER}, {37, 10, MASTERY_MASTER}, {38, 11, MASTERY_GRANDMASTER}},
         {138, 139, 140, 148, 263, 271, 252, 248, 249, 253}, {5, 5, 5, 5, 1, 1, 1, 1, 1, 1}, {122, 123, 124, 125}},
    }};
    const auto roster = mm8::parseRoster(data->textData("roster.txt"));
    ASSERT_EQ(roster.size(), 50u);
    for (const auto &entry : expected) {
        SCOPED_TRACE(entry.roster);
        const auto &actual = roster[entry.roster];
        EXPECT_EQ(actual.classType, entry.clazz);
        EXPECT_EQ(actual.level, entry.level);
        EXPECT_EQ(actual.picture, entry.face);
        EXPECT_EQ(actual.voice, entry.voice);
        EXPECT_EQ(actual.questBit, entry.receipt);
        for (int native = 0; native < 39; ++native) {
            SCOPED_TRACE(native);
            const auto found = std::ranges::find(entry.skills, native, &ExpectedSkill::native);
            const auto value = found == entry.skills.end() ? CombinedSkillValue::none() : CombinedSkillValue(found->rank, found->mastery);
            EXPECT_EQ(actual.skills[*mm8::engineSkill(native)], value);
        }
        std::array<int, 12> counts = {};
        counts[11] = static_cast<int>(entry.knownSpells.size());
        EXPECT_EQ(actual.spellCounts, counts);
        EXPECT_EQ(mm8::rosterSpells(actual), entry.knownSpells);
        EXPECT_EQ(mm8::rosterSpellbookSchool(actual), 11);
        ASSERT_EQ(actual.items.size(), 10u);
        for (int item = 0; item < 10; ++item) {
            SCOPED_TRACE(item);
            EXPECT_EQ(actual.items[item].item, entry.itemIds[item]);
            EXPECT_EQ(std::to_underlying(actual.items[item].treasureLevel), entry.treasureLevels[item]);
        }
    }
}
