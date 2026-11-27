#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8CreationRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"

#include "Utility/Exception.h"
#include "Utility/System/Path.h"

// One synthetic section spans both the switch byte table in code and the class arrays in data.
static constexpr std::uint32_t kDataAddress = 0x48F000;
static constexpr std::uint32_t kDataSize = 0x71000;

static Blob makeImage(std::uint32_t timestamp, std::uint32_t imageSize, const std::string &data) {
    return makeSyntheticPe(timestamp, imageSize, kDataAddress, Blob::fromString(data), kDataSize).withDisplayPath("test/MM8-Rel.exe");
}

static std::string refusal(std::uint32_t timestamp, std::uint32_t imageSize) {
    try {
        mm8::Executable exe(makeImage(timestamp, imageSize, std::string(16, '\0')));
    } catch (const Exception &e) {
        return e.what();
    }
    return {};
}

UNIT_TEST(MM8Executable, RecognizesGog10) {
    // Only GOG's MM8-Rel.exe holds readable tables at the addresses MM8 reads. The files beside it are refused by name.
    EXPECT_NO_THROW(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, std::string(16, '\0'))));
    EXPECT_NE(refusal(0xBC9B32C1, 0x7000).find("launcher"), std::string::npos);
    EXPECT_NE(refusal(0x38A317B0, 0xC1B000).find("MM8.ICD"), std::string::npos);
    EXPECT_NE(refusal(0x42EE05DE, 0xC1B000).find("version 1.1"), std::string::npos);
    EXPECT_NE(refusal(1, 2).find("is not MM8-Rel.exe"), std::string::npos);
}

UNIT_TEST(MM8Executable, DecodesClassTables) {
    // Class tables are read by MM8's own class and skill numbers, and out-of-range masteries are refused.
    std::string data(kDataSize, '\0');
    auto at = [&](std::uint32_t address) -> char & { return data[address - kDataAddress]; };
    at(0x4FF9EC + 14) = 50; // HP base of class 14.
    at(0x4FFA1C + 4) = 0; // SP per level of class 4.
    at(0x4FFA2C + (3 * 7 + 6) * 4 + 1) = 25; // Max Luck of class 3.
    at(0x4FFBEC + 7 * 39 + 23) = 2; // Family 7 is given skill 23.
    at(0x4FFD24 + 15 * 39 + 38) = 4; // Class 15 reaches grandmaster in skill 38.
    at(0x48F6AE + 2) = 1; // Select the Personality branch.
    at(0x48F6AE + 4) = 2; // Select the immediate zero-SP branch.

    mm8::ClassRules rules = mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data)));
    EXPECT_EQ(rules.hpBase[14], 50);
    EXPECT_EQ(rules.spPerLevel[4], 0);
    EXPECT_EQ(rules.startingStats[3][6].max, 25);
    EXPECT_EQ(rules.startingSkills[7][23], 2);
    EXPECT_EQ(rules.masteryCaps[15][38], 4);
    EXPECT_EQ(rules.manaAttribute[0], mm8::ManaAttribute::Intellect);
    EXPECT_EQ(rules.manaAttribute[2], mm8::ManaAttribute::Personality);
    EXPECT_EQ(rules.manaAttribute[4], mm8::ManaAttribute::None);

    at(0x48F6AE + 4) = 3;
    EXPECT_THROW((void) mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
    at(0x48F6AE + 4) = 2;

    at(0x4FFD24) = 5;
    EXPECT_THROW((void) mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
}

UNIT_TEST(MM8Executable, OwnedExecutable) {
    // The owner's MM8-Rel.exe gives every family two starting skills, except the Dragon, which is given its ability.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    mm8::ClassRules rules = mm8::decodeClassRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    for (int family = 0; family < mm8::kClassFamilyCount - 1; family++) {
        SCOPED_TRACE(family);
        EXPECT_EQ(std::ranges::count(rules.startingSkills[family], 2), 2);
    }
    EXPECT_EQ(std::ranges::count(rules.startingSkills[7], 2), 1);
    EXPECT_EQ(rules.startingSkills[7][23], 2); // Dragon ability.
    for (int skill = 0; skill <= 20; skill++)
        EXPECT_EQ(rules.masteryCaps[14][skill], 0) << skill; // A Dragon learns no weapon, armor or magic skill.
    EXPECT_EQ(rules.spPerLevel[4], 0); // Knight.
    EXPECT_EQ(rules.manaAttribute[4], mm8::ManaAttribute::None);
    EXPECT_EQ(rules.manaAttribute[0], mm8::ManaAttribute::Intellect); // Necromancer.
    EXPECT_EQ(rules.manaAttribute[2], mm8::ManaAttribute::Personality); // Cleric.

    for (const char *other : {"MM8.exe", "MM8.ICD"}) {
        SCOPED_TRACE(other);
        try {
            mm8::Executable exe(Blob::fromFile(Path(path) / other));
            ADD_FAILURE() << "Accepted";
        } catch (const Exception &e) {
            EXPECT_NE(std::string(e.what()).find(other), std::string::npos) << e.what();
        }
    }
}

UNIT_TEST(MM8Creation, ProtagonistBudgetUsesClassExchangeRates) {
    std::array<mm8::StartingStat, mm8::kStatCount> rules;
    rules.fill({10, 25, 1, 1});
    std::array<int, mm8::kStatCount> stats;
    stats.fill(10);
    EXPECT_EQ(mm8::creationPointsRemaining(rules, stats), 15);
    rules[0] = {10, 25, 2, 1}; // Raising this stat costs two points.
    stats[0] = 13;
    EXPECT_EQ(mm8::creationPointsRemaining(rules, stats), 9);
    stats[0] = 8;
    EXPECT_EQ(mm8::creationPointsRemaining(rules, stats), 16);
    rules[0] = {10, 25, 1, 2}; // Raising this stat grants two stat points.
    stats[0] = 14;
    EXPECT_EQ(mm8::creationPointsRemaining(rules, stats), 13);
    stats[0] = 8;
    EXPECT_EQ(mm8::creationPointsRemaining(rules, stats), 19);
    rules[0].gain = 0;
    EXPECT_THROW(mm8::creationPointsRemaining(rules, stats), Exception);
}

UNIT_TEST(MM8Creation, StatButtonsRespectInvestmentFloorAndMaximum) {
    const mm8::StartingStat expensive{10, 25, 2, 1};
    EXPECT_EQ(mm8::increasedCreationStat(expensive, 10, 1), 10);
    EXPECT_EQ(mm8::increasedCreationStat(expensive, 10, 2), 11);
    EXPECT_EQ(mm8::increasedCreationStat(expensive, 25, 15), 25);
    EXPECT_EQ(mm8::decreasedCreationStat(expensive, 10), 8);
    EXPECT_EQ(mm8::decreasedCreationStat(expensive, 8), 8);
    EXPECT_EQ(mm8::increasedCreationStat(expensive, 8, 1), 10);
    const mm8::StartingStat generous{10, 25, 1, 2};
    EXPECT_EQ(mm8::increasedCreationStat(generous, 10, 1), 12);
    EXPECT_EQ(mm8::decreasedCreationStat(generous, 12), 10);
    EXPECT_EQ(mm8::decreasedCreationStat(generous, 9), 8);
    EXPECT_EQ(mm8::decreasedCreationStat(generous, 8), 8);
    EXPECT_EQ(mm8::increasedCreationStat(generous, 8, 1), 8);
    EXPECT_EQ(mm8::increasedCreationStat(generous, 8, 2), 9);
}

UNIT_TEST(MM8Executable, SpellTableRefusesNegativeValues) {
    // A negative spell cost or recovery means the table isn't where MM8-Rel.exe keeps it.
    std::string data(kDataSize, '\0');
    data[0x4F6860 - kDataAddress + 20 * 5 + 8] = '\xFF';
    data[0x4F6860 - kDataAddress + 20 * 5 + 9] = '\xFF';
    EXPECT_THROW((void) mm8::decodeSpellRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
}

UNIT_TEST(MM8Executable, OwnedSpellTable) {
    // MM8-Rel.exe keeps MM7's costs for shared spells and real costs for the racial schools, and leaves unused rows zero.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const std::array<mm8::SpellRule, mm8::kSpellRowCount> rules = mm8::decodeSpellRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    EXPECT_EQ(rules[2].mana, (std::array<int, 4>{2, 2, 2, 2})); // Fire Bolt.
    EXPECT_EQ(rules[2].recovery, (std::array<int, 4>{110, 110, 100, 90}));
    EXPECT_EQ(rules[2].damageDiceSides, 3);
    EXPECT_EQ(rules[100].mana[0], 5); // Glamour, the first Dark Elf spell.
    EXPECT_EQ(rules[103].damageDiceSides, 17); // Darkfire Bolt.
    EXPECT_EQ(rules[104].mana, (std::array<int, 4>{})); // An unused racial slot.
}
