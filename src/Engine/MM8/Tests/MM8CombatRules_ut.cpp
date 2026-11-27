#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8CombatRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/mm7_data.h"

#include "Utility/Exception.h"
#include "Utility/System/Path.h"

static constexpr std::uint32_t kDataAddress = 0x4F2000;
static constexpr std::uint32_t kDataSize = 0xF000;

// Copies of the file-local MM7 tables in Character.cpp.
static constexpr std::array<std::array<int, 19>, 7> kMM7ConditionStatPercent = {{
    {100, 100, 100, 120, 50, 200, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 100, 100},
    {100, 100, 100, 50, 25, 10, 100, 100, 75, 60, 50, 30, 100, 100, 100, 100, 100, 1, 100},
    {100, 100, 100, 50, 25, 10, 100, 100, 75, 60, 50, 30, 100, 100, 100, 100, 100, 1, 100},
    {100, 100, 100, 100, 50, 150, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 100, 100},
    {100, 100, 100, 50, 10, 100, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 50, 100},
    {100, 100, 100, 120, 20, 120, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 50, 100},
    {100, 100, 100, 100, 200, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100},
}};
static constexpr std::array<std::array<int, 4>, 7> kMM7AgeStatPercent = {{
    {100, 75, 40, 10}, {100, 150, 100, 10}, {100, 150, 100, 10}, {100, 75, 40, 10},
    {100, 100, 40, 10}, {100, 100, 40, 10}, {100, 100, 100, 100},
}};
static constexpr std::array<int, 4> kMM7AgeThresholds = {50, 100, 150, 0xFFFF};
static constexpr std::array<int, 29> kMM7StatBonusThresholds = {
    500, 400, 350, 300, 275, 250, 225, 200, 175, 150, 125, 100, 75, 50, 40,
    35, 30, 25, 21, 19, 17, 15, 13, 11, 9, 7, 5, 3, 0};
static constexpr std::array<int, 29> kMM7StatBonuses = {
    30, 25, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8,
    7, 6, 5, 4, 3, 2, 1, 0, -1, -2, -3, -4, -5, -6};

static mm8::CombatRules decode(const std::string &data) {
    Blob image = makeSyntheticPe(0x38A317B0, 0xC1D000, kDataAddress, Blob::fromString(data), kDataSize);
    return mm8::decodeCombatRules(mm8::Executable(std::move(image).withDisplayPath("test/MM8-Rel.exe")));
}

UNIT_TEST(MM8CombatRules, DecodesTables) {
    // Each table is read at its own address with its own element size, and values the exe can't index with are refused.
    std::string data(kDataSize, '\0');
    auto at = [&](std::uint32_t address) -> char & { return data[address - kDataAddress]; };
    at(0x4FFF94 + 2 * 12) = 40; // Last recovery slot.
    at(0x4FFFB0 + 4 * 17) = 5; // Least important condition.
    at(0x500000 + 19 * 6 + 18) = 90; // Luck without a condition.
    at(0x500088 + 4 * 3 + 1) = 1; // Last age threshold.
    at(0x500098 + 4 * 6 + 3) = 80; // Luck in the last age bracket.
    at(0x5000B4 + 2 * 27) = 3; // Second to last stat bonus threshold.
    at(0x5000F0 + 28) = '\xFA'; // Last stat bonus.

    mm8::CombatRules rules = decode(data);
    EXPECT_EQ(rules.weaponRecovery[12], 40);
    EXPECT_EQ(rules.conditionOrder[17], 5);
    EXPECT_EQ(rules.conditionStatPercent[6][18], 90);
    EXPECT_EQ(rules.ageThresholds[3], 256);
    EXPECT_EQ(rules.ageStatPercent[6][3], 80);
    EXPECT_EQ(rules.statBonusSteps[27].threshold, 3);
    EXPECT_EQ(rules.statBonusSteps[28].bonus, -6);

    const std::array<std::pair<std::uint32_t, char>, 3> refused = {{
        {0x4FFF94 + 1, '\x80'}, // Negative recovery.
        {0x4FFFB0, 18}, // Condition past the last one.
        {0x5000B4 + 2 * 28, 1}, // No zero threshold at the end.
    }};
    for (const auto &[address, value] : refused) {
        SCOPED_TRACE(address);
        std::string broken = data;
        broken[address - kDataAddress] = value;
        EXPECT_THROW((void) decode(broken), Exception);
    }
}

UNIT_TEST(MM8CombatRules, OwnedMatchesMM7) {
    // MM8-Rel.exe holds MM7's weapon recovery, condition, ageing and stat bonus tables, so MM8 can reuse the ones
    // OpenEnroth hardcodes for MM7.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const mm8::CombatRules rules = mm8::decodeCombatRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    for (int skill = 0; skill < mm8::kWeaponRecoveryCount - 1; skill++)
        EXPECT_EQ(rules.weaponRecovery[skill], base_recovery_times_per_weapon_type[*mm8::engineSkill(skill)].ticks()) << skill;
    EXPECT_EQ(rules.weaponRecovery[12], 100);

    const std::array<Condition, 18> mm7Order = {
        CONDITION_ERADICATED, CONDITION_PETRIFIED, CONDITION_DEAD, CONDITION_ZOMBIE, CONDITION_UNCONSCIOUS,
        CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_DISEASE_SEVERE, CONDITION_POISON_SEVERE,
        CONDITION_DISEASE_MEDIUM, CONDITION_POISON_MEDIUM, CONDITION_DISEASE_WEAK, CONDITION_POISON_WEAK,
        CONDITION_INSANE, CONDITION_DRUNK, CONDITION_FEAR, CONDITION_WEAK, CONDITION_CURSED};
    for (int i = 0; i < mm8::kConditionCount; i++)
        EXPECT_EQ(rules.conditionOrder[i], std::to_underlying(mm7Order[i])) << i;

    EXPECT_EQ(rules.conditionStatPercent, kMM7ConditionStatPercent);
    EXPECT_EQ(rules.ageThresholds, kMM7AgeThresholds);
    EXPECT_EQ(rules.ageStatPercent, kMM7AgeStatPercent);
    for (int step = 0; step < mm8::kStatBonusStepCount; step++) {
        EXPECT_EQ(rules.statBonusSteps[step].threshold, kMM7StatBonusThresholds[step]) << step;
        EXPECT_EQ(rules.statBonusSteps[step].bonus, kMM7StatBonuses[step]) << step;
    }
}
