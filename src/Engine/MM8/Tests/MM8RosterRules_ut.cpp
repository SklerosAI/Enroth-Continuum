#include <memory>
#include <optional>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Roster.h"
#include "Engine/MM8/MM8RosterRules.h"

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
