#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8CreationRules.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8Portraits.h"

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

UNIT_TEST(MM8Portraits, NativeDispatchRefusesUnknownTargets) {
    std::string data(kDataSize, '\0');
    const auto put32 = [&data](std::uint32_t address, std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            data.at(address - kDataAddress + i) = static_cast<char>(value >> (i * 8));
    };
    data.replace(0x4FFF00 - kDataAddress, 14, "synthetic-face");
    for (int face = 0; face < mm8::kPortraitCount; ++face)
        put32(0x4FEB88 + face * 4, 0x4FFF00);
    put32(0x4911D7, 0x4911D6); // Native default Knight branch.
    for (int face = 0; face < mm8::kClassFaceCount; ++face)
        put32(0x491240 + face * 4, 0x49123D);
    put32(0x491240 + 4, 0x49123A);

    const auto rules = mm8::decodePortraitRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data)));
    EXPECT_EQ(rules.stems.back(), "synthetic-face");
    EXPECT_EQ(rules.nativeClasses.front(), 4);
    EXPECT_EQ(rules.sexes[0], SEX_MALE);
    EXPECT_EQ(rules.sexes[1], SEX_FEMALE);
    put32(0x4911D7, 0xFFFFFFFF);
    EXPECT_THROW(mm8::decodePortraitRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
    put32(0x4911D7, 0x4911D6);
    put32(0x491240, 0xFFFFFFFF);
    EXPECT_THROW(mm8::decodePortraitRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
}

UNIT_TEST(MM8Portraits, OwnedCreationFacesExcludeDragonsAndPromotions) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    const auto rules = mm8::decodePortraitRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    std::array<bool, mm8::kClassCount> selectable = {};
    for (int face = 0; face < mm8::kStartingFaceCount; ++face) {
        ASSERT_TRUE(mm8::isStartingClass(rules.nativeClasses[face])) << face;
        selectable[rules.nativeClasses[face]] = true;
    }
    EXPECT_EQ(std::ranges::count(selectable, true), 7);
    EXPECT_EQ(rules.nativeClasses[24], 14);
    EXPECT_FALSE(mm8::isStartingClass(14));
    EXPECT_FALSE(mm8::isStartingClass(1));
    EXPECT_FALSE(mm8::isStartingClass(-2));
    EXPECT_FALSE(mm8::isStartingClass(16));
    for (const auto &stem : rules.stems)
        EXPECT_FALSE(stem.empty());
}

UNIT_TEST(MM8CreationItems, OwnedDispatchIncludesRacialSpellsAndNativeEquipment) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    const auto grants = mm8::decodeCreationItems(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    EXPECT_EQ(grants[0].item, 79); // Staff, different from MM7's starter staff.
    EXPECT_EQ(grants[8].item, 99); // Shield.
    EXPECT_EQ(grants[12].nativeSpell, 1);
    EXPECT_EQ(grants[21].nativeSpell, 100);
    EXPECT_EQ(grants[22].nativeSpell, 111);
    EXPECT_EQ(grants[23].nativeSpell, 122);
    EXPECT_EQ(grants[21].item, 0);
    EXPECT_TRUE(grants[26].reagent);
    EXPECT_FALSE(grants[25].reagent);
}

UNIT_TEST(MM8CreationItems, UnknownDispatchRefusesBeforePublishingAPlan) {
    std::string data(kDataSize, '\0');
    const auto put32 = [&data](std::uint32_t address, std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            data.at(address - kDataAddress + i) = static_cast<char>(value >> (i * 8));
    };
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        put32(0x4960EF + skill * 4, 0x496084);
    EXPECT_NO_THROW(mm8::decodeCreationItems(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))));
    put32(0x4960EF, 0xFFFFFFFF);
    EXPECT_THROW(mm8::decodeCreationItems(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
    put32(0x4960EF, 0x495F36);
    EXPECT_THROW(mm8::decodeCreationItems(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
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
    EXPECT_THROW((void) mm8::decodeSpellRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data)), true), Exception);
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

UNIT_TEST(MM8Executable, PsychicShockOptionalProjectionKeepsNativeDecodeAndChangesOnlyTheOriginalSidesField) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    const mm8::Executable original(Blob::fromFile(Path(path) / "MM8-Rel.exe"));
    const auto native = mm8::decodeSpellRules(original);
    const auto off = mm8::decodeSpellRules(original, false);
    const auto fixed = mm8::decodeSpellRules(original, true);
    EXPECT_EQ(native[65].damageAdd, 12);
    EXPECT_EQ(native[65].damageDiceSides, 1);
    EXPECT_EQ(fixed[65].mana, (std::array<int, 4>{25, 25, 25, 25}));
    EXPECT_EQ(fixed[65].recovery, (std::array<int, 4>{110, 110, 110, 100}));
    for (int spell = 0; spell < mm8::kSpellRowCount; ++spell) {
        SCOPED_TRACE(spell);
        EXPECT_EQ(off[spell].mana, native[spell].mana);
        EXPECT_EQ(off[spell].recovery, native[spell].recovery);
        EXPECT_EQ(off[spell].damageAdd, native[spell].damageAdd);
        EXPECT_EQ(off[spell].damageDiceSides, native[spell].damageDiceSides);
        EXPECT_EQ(fixed[spell].mana, native[spell].mana);
        EXPECT_EQ(fixed[spell].recovery, native[spell].recovery);
        EXPECT_EQ(fixed[spell].damageAdd, native[spell].damageAdd);
        EXPECT_EQ(fixed[spell].damageDiceSides, spell == 65 ? 12 : native[spell].damageDiceSides);
    }
}

UNIT_TEST(MM8Executable, PsychicShockProjectionRequiresTheCompleteNumericBankBeyondVersionAndOneRecognizableRow) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    const mm8::Executable original(Blob::fromFile(Path(path) / "MM8-Rel.exe"));
    std::string data(kDataSize, '\0');
    constexpr uint32_t bank = 0x4F6860;
    for (uint32_t i = 0; i < 133 * 20; ++i)
        data[bank - kDataAddress + i] = static_cast<char>(original.u8(bank + i));
    // The owned numeric bank, not unrelated executable bytes, supplies this provider identity.
    const mm8::Executable copiedBank(makeImage(0x38A317B0, 0xC1D000, data));
    EXPECT_EQ(mm8::decodeSpellRules(copiedBank, true)[65].damageDiceSides, 12);
    for (int mutation : {0, 1, 2}) {
        SCOPED_TRACE(mutation);
        std::string changed = data;
        if (mutation == 0)
            changed[bank - kDataAddress + 65 * 20 + 17] = 5; // A later provider's explicit Psychic Shock dice.
        else if (mutation == 1)
            changed[bank - kDataAddress + 2 * 20 + 16] ^= 1; // An unrelated formula differs while row65 still looks original.
        else
            changed[bank - kDataAddress + 132 * 20 + 19] ^= 1; // Even a decoded-away opaque field retires complete-bank identity.
        const mm8::Executable unknown(makeImage(0x38A317B0, 0xC1D000, changed));
        const auto native = mm8::decodeSpellRules(unknown);
        const auto requested = mm8::decodeSpellRules(unknown, true);
        EXPECT_EQ(requested[65].damageDiceSides, mutation == 0 ? 5 : 1);
        for (int spell = 0; spell < mm8::kSpellRowCount; ++spell) {
            EXPECT_EQ(requested[spell].mana, native[spell].mana);
            EXPECT_EQ(requested[spell].recovery, native[spell].recovery);
            EXPECT_EQ(requested[spell].damageAdd, native[spell].damageAdd);
            EXPECT_EQ(requested[spell].damageDiceSides, native[spell].damageDiceSides);
        }
    }
}

// Independent legal starting rows reviewed against the original executable. Promoted and Dragon rows are outside
// this creation-point gate. The expected values do not come from decodeClassRules or the runtime catalog.
static constexpr std::array<int, 7> kNativeCreationUnitClasses = {0, 2, 4, 6, 8, 10, 12};
static constexpr std::array<std::array<mm8::StartingStat, mm8::kStatCount>, 7> kNativeCreationUnitStats = {{
    {{{11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{14, 35, 1, 2}, {7, 15, 2, 1}, {7, 15, 2, 1}, {14, 35, 1, 2}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{14, 30, 1, 2}, {7, 20, 2, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{11, 25, 1, 1}, {11, 25, 1, 1}, {11, 25, 1, 1}, {7, 20, 2, 1}, {14, 30, 1, 2}, {11, 25, 1, 1}, {11, 25, 1, 1}}},
    {{{11, 30, 1, 1}, {11, 30, 1, 1}, {11, 30, 1, 1}, {11, 30, 1, 1}, {11, 30, 1, 1}, {11, 30, 1, 1}, {11, 30, 1, 1}}},
}};

static std::array<int, mm8::kStatCount> nativeCreationUnitBases(int family) {
    std::array<int, mm8::kStatCount> result;
    for (int stat = 0; stat < mm8::kStatCount; ++stat)
        result[stat] = kNativeCreationUnitStats[family][stat].base;
    return result;
}

UNIT_TEST(MM8Creation, OwnedLegalStartingStatsMatchIndependentNativeCells) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const auto actual = mm8::decodeClassRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    for (int family = 0; family < 7; ++family) {
        SCOPED_TRACE(kNativeCreationUnitClasses[family]);
        for (int stat = 0; stat < mm8::kStatCount; ++stat) {
            SCOPED_TRACE(stat);
            const auto &expected = kNativeCreationUnitStats[family][stat];
            const auto &decoded = actual.startingStats[kNativeCreationUnitClasses[family]][stat];
            EXPECT_EQ(decoded.base, expected.base);
            EXPECT_EQ(decoded.max, expected.max);
            EXPECT_EQ(decoded.cost, expected.cost);
            EXPECT_EQ(decoded.gain, expected.gain);
        }
    }
}

UNIT_TEST(MM8Creation, AllLegalStatCellsPreserveRefundFloorsAndInversePurchases) {
    struct Step {
        bool raise;
        int fromBase;
        int remaining;
    };
    // Finite native click outcomes for the three exchange shapes. Negative offsets are real below-base choices.
    const std::array<Step, 7> equal = {{{true, 1, 14}, {false, 0, 15}, {false, -1, 16}, {false, -2, 17},
                                      {false, -2, 17}, {true, -1, 16}, {true, 0, 15}}};
    const std::array<Step, 7> generous = {{{true, 2, 14}, {false, 0, 15}, {false, -1, 17}, {false, -2, 19},
                                         {false, -2, 19}, {true, -1, 17}, {true, 0, 15}}};
    const std::array<Step, 5> expensive = {{{true, 1, 13}, {false, 0, 15}, {false, -2, 16},
                                          {false, -2, 16}, {true, 0, 15}}};
    std::array<int, 3> shapeCounts = {};
    for (int family = 0; family < 7; ++family) {
        SCOPED_TRACE(kNativeCreationUnitClasses[family]);
        const auto &rules = kNativeCreationUnitStats[family];
        const auto bases = nativeCreationUnitBases(family);
        EXPECT_EQ(mm8::creationPointsRemaining(rules, bases), 15);
        for (int stat = 0; stat < mm8::kStatCount; ++stat) {
            SCOPED_TRACE(stat);
            const auto &rule = rules[stat];
            const auto check = [&](const auto &steps) {
                auto current = bases;
                for (std::size_t index = 0; index < steps.size(); ++index) {
                    SCOPED_TRACE(index);
                    const auto &step = steps[index];
                    current[stat] = step.raise
                        ? mm8::increasedCreationStat(rule, current[stat], mm8::creationPointsRemaining(rules, current))
                        : mm8::decreasedCreationStat(rule, current[stat]);
                    auto expected = bases;
                    expected[stat] += step.fromBase;
                    EXPECT_EQ(current, expected); // Every other stat remains the independently specified base.
                    EXPECT_EQ(mm8::creationPointsRemaining(rules, current), step.remaining);
                }
            };
            if (rule.cost == 1 && rule.gain == 1) {
                ++shapeCounts[0];
                check(equal);
            } else if (rule.cost == 1 && rule.gain == 2) {
                ++shapeCounts[1];
                check(generous);
            } else {
                ASSERT_EQ(rule.cost, 2);
                ASSERT_EQ(rule.gain, 1);
                ++shapeCounts[2];
                check(expensive);
            }
        }
    }
    EXPECT_EQ(shapeCounts, (std::array<int, 3>{41, 4, 4}));
}

UNIT_TEST(MM8Creation, EveryLegalCapRefusesAnotherRaiseWithTheFullCostAvailable) {
    const std::array<std::array<int, mm8::kStatCount>, 7> largestReachable = {{
    {25, 25, 25, 25, 25, 25, 25},
    {25, 25, 25, 25, 25, 25, 25},
    {25, 25, 25, 25, 25, 25, 25},
    {34, 15, 15, 34, 25, 25, 25},
    {30, 20, 25, 25, 25, 25, 25},
    {25, 25, 25, 20, 30, 25, 25},
    {30, 30, 30, 30, 30, 30, 30},
    }};
    for (int family = 0; family < 7; ++family) {
        SCOPED_TRACE(kNativeCreationUnitClasses[family]);
        for (int stat = 0; stat < mm8::kStatCount; ++stat) {
            SCOPED_TRACE(stat);
            const auto &rule = kNativeCreationUnitStats[family][stat];
            const int endpoint = largestReachable[family][stat];
            // This unit isolates the cap guard with ample budget. Actual-input tests establish reachability.
            EXPECT_EQ(mm8::increasedCreationStat(rule, endpoint, 15), endpoint);
        }
    }
    // Both original Troll maxima are35, but the native +2 step stops at34 and may not round the final purchase to35.
    EXPECT_EQ(kNativeCreationUnitStats[3][0].max, 35);
    EXPECT_EQ(kNativeCreationUnitStats[3][3].max, 35);
    EXPECT_EQ(mm8::increasedCreationStat(kNativeCreationUnitStats[3][0], 32, 1), 34);
    EXPECT_EQ(mm8::increasedCreationStat(kNativeCreationUnitStats[3][3], 32, 1), 34);
}

UNIT_TEST(MM8Creation, AsymmetricNativeCellsRequireTheFullCostInBothDirections) {
    struct CostCase {
        int family;
        int stat;
        int current;
        int bought;
    };
    // Four below-base repurchases and four ordinary raises each cost two points, with distinct native cells.
    const std::array<CostCase, 8> cases = {{{3, 0, 13, 14}, {3, 3, 13, 14}, {4, 0, 13, 14}, {5, 4, 13, 14},
                                         {3, 1, 7, 8}, {3, 2, 7, 8}, {4, 1, 7, 8}, {5, 3, 7, 8}}};
    for (const auto &entry : cases) {
        SCOPED_TRACE(kNativeCreationUnitClasses[entry.family]);
        SCOPED_TRACE(entry.stat);
        const auto &rule = kNativeCreationUnitStats[entry.family][entry.stat];
        EXPECT_EQ(mm8::increasedCreationStat(rule, entry.current, 0), entry.current);
        EXPECT_EQ(mm8::increasedCreationStat(rule, entry.current, 1), entry.current);
        EXPECT_EQ(mm8::increasedCreationStat(rule, entry.current, 2), entry.bought);
        EXPECT_EQ(mm8::decreasedCreationStat(rule, entry.bought), entry.current);
    }
}

UNIT_TEST(MM8Creation, EveryLegalFamilyHasTheRecordedExactZeroAllocation) {
    const std::array<std::array<int, mm8::kStatCount>, 7> allocations = {{
    {25, 12, 11, 11, 11, 11, 11},
    {25, 12, 11, 11, 11, 11, 11},
    {25, 12, 11, 11, 11, 11, 11},
    {14, 7, 7, 14, 25, 12, 11},
    {14, 7, 25, 12, 11, 11, 11},
    {25, 12, 11, 7, 14, 11, 11},
    {26, 11, 11, 11, 11, 11, 11},
    }};
    for (int family = 0; family < 7; ++family) {
        SCOPED_TRACE(kNativeCreationUnitClasses[family]);
        const auto &rules = kNativeCreationUnitStats[family];
        EXPECT_TRUE(mm8::hasCreationPointAllocation(rules));
        EXPECT_EQ(mm8::creationPointsRemaining(rules, allocations[family]), 0);
        auto oneRemaining = allocations[family];
        --oneRemaining[6]; // Every legal Luck cell uses the independently recorded1:1 exchange.
        EXPECT_EQ(mm8::creationPointsRemaining(rules, oneRemaining), 1);
        auto overspent = allocations[family];
        ++overspent[6];
        EXPECT_EQ(mm8::creationPointsRemaining(rules, overspent), -1);
    }
}

UNIT_TEST(MM8Creation, SignedPointArithmeticTruncatesOffGridTermsTowardZero) {
    // Deliberately declared off-grid inputs exercise the original signed IDIV arithmetic, not UI reachability.
    // Troll Might15 spends trunc(-1/2)=0; Might17 spends trunc(-3/2)=-1. Intellect6 refunds trunc(1/2)=0.
    const auto &rules = kNativeCreationUnitStats[3];
    EXPECT_EQ(mm8::creationPointsRemaining(rules, {15, 7, 7, 14, 11, 11, 11}), 15);
    EXPECT_EQ(mm8::creationPointsRemaining(rules, {17, 7, 7, 14, 11, 11, 11}), 14);
    EXPECT_EQ(mm8::creationPointsRemaining(rules, {14, 6, 7, 14, 11, 11, 11}), 15);
    // All fields are within their native bounds, but odd Might15 is off-grid. Its zero term leaves exactly-1.
    EXPECT_EQ(mm8::creationPointsRemaining(rules, {15, 15, 7, 14, 11, 11, 11}), -1);
    EXPECT_EQ(mm8::creationPointsRemaining(rules, {17, 15, 7, 14, 11, 11, 11}), -2);
}

// Independent original-native creation oracle. Codes0/1/2 mean unavailable/optional/required; these literal rows
// are not calculated from the decoder or runtime catalog. The Dragon catalog row does not make it creatable.
static constexpr std::array<std::string_view, 8> kNativeCreationUnitSkillCodes = {
    "201000000100111000002000000010000010011",
    "100000201100000011200000010011000000001",
    "020111001210000000000000001101000001000",
    "110101200100000000000000001100200011000",
    "100210100110000020000000000101010001000",
    "011002000100110000000200110001010000000",
    "021100001100000001000020000000110010010",
    "000000000000000000000002000000000000000",
};

UNIT_TEST(MM8CreationSkills, OwnedAllEightFamiliesMatchIndependentSkillCodes) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const auto actual = mm8::decodeClassRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    std::array<int, 3> totals = {};
    for (int family = 0; family < 8; ++family) {
        SCOPED_TRACE(family);
        const auto expected = kNativeCreationUnitSkillCodes[family];
        ASSERT_EQ(expected.size(), 39u);
        std::array<int, 3> counts = {};
        for (int skill = 0; skill < 39; ++skill) {
            SCOPED_TRACE(skill);
            EXPECT_EQ(actual.startingSkills[family][skill], expected[skill] - '0');
            ASSERT_GE(actual.startingSkills[family][skill], 0);
            ASSERT_LE(actual.startingSkills[family][skill], 2);
            ++counts[actual.startingSkills[family][skill]];
            ++totals[actual.startingSkills[family][skill]];
        }
        EXPECT_EQ(counts, (family == 7 ? std::array<int, 3>{38, 0, 1} : std::array<int, 3>{28, 9, 2}));
    }
    EXPECT_EQ(totals, (std::array<int, 3>{234, 63, 15}));
    EXPECT_EQ(actual.startingSkills[7][23], 2); // Sole required Dragon ability; no optional creation choices.
}

UNIT_TEST(MM8CreationSkills, RefusesNonNativeStartingSkillCodes) {
    std::string data(kDataSize, '\0');
    for (int family = 0; family < 8; ++family)
        for (int skill = 0; skill < 39; ++skill)
            data[0x4FFBEC - kDataAddress + 39 * family + skill] = kNativeCreationUnitSkillCodes[family][skill] - '0';
    EXPECT_NO_THROW((void)mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))));
    // Required, optional and unavailable positions plus the separate Dragon row must all retain the0..2 domain.
    for (const auto &[family, skill] : std::array{std::pair{0, 0}, std::pair{0, 2}, std::pair{0, 1}, std::pair{7, 23}}) {
        SCOPED_TRACE(family);
        SCOPED_TRACE(skill);
        char &code = data[0x4FFBEC - kDataAddress + 39 * family + skill];
        const char original = code;
        for (unsigned int invalid : {3u, 255u}) {
            SCOPED_TRACE(invalid);
            code = static_cast<char>(invalid);
            EXPECT_THROW((void)mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))), Exception);
        }
        code = original;
    }
    EXPECT_NO_THROW((void)mm8::decodeClassRules(mm8::Executable(makeImage(0x38A317B0, 0xC1D000, data))));
}

UNIT_TEST(MM8CreationSkills, OwnedCreationFacesExposeSevenFamiliesAndExcludeDragon) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const auto portraits = mm8::decodePortraitRules(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    const std::array<int, 24> expectedClasses = {4, 4, 4, 4, 2, 2, 2, 2, 0, 0, 0, 0, 12, 12, 12, 12, 10, 10, 10, 10, 8, 8, 6, 6};
    const std::array<int, 7> legalClasses = {0, 2, 4, 6, 8, 10, 12};
    for (int face = 0; face < 24; ++face) {
        SCOPED_TRACE(face);
        EXPECT_EQ(portraits.nativeClasses[face], expectedClasses[face]);
        EXPECT_TRUE(mm8::isStartingClass(portraits.nativeClasses[face]));
    }
    for (int native = -1; native <= 16; ++native)
        EXPECT_EQ(mm8::isStartingClass(native), std::ranges::find(legalClasses, native) != legalClasses.end()) << native;
    EXPECT_EQ(mm8::kStartingFaceCount, 24);
    EXPECT_EQ(portraits.nativeClasses[24], 14);
    EXPECT_EQ(portraits.nativeClasses[25], 14);
    EXPECT_FALSE(mm8::isStartingClass(14));
}

UNIT_TEST(MM8CreationItems, OwnedAllThirtyNineGrantRowsMatchIndependentDispatch) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";

    const std::array<mm8::CreationSkillGrant, 39> expected = {{
    {79, 0, false}, // Native skill0.
    {1, 0, false}, // Native skill1.
    {21, 0, false}, // Native skill2.
    {31, 0, false}, // Native skill3.
    {41, 0, false}, // Native skill4.
    {56, 0, false}, // Native skill5.
    {66, 0, false}, // Native skill6.
    {0, 0, false}, // Native skill7.
    {99, 0, false}, // Native skill8.
    {84, 0, false}, // Native skill9.
    {89, 0, false}, // Native skill10.
    {94, 0, false}, // Native skill11.
    {401, 1, false}, // Native skill12.
    {412, 12, false}, // Native skill13.
    {423, 23, false}, // Native skill14.
    {434, 34, false}, // Native skill15.
    {445, 45, false}, // Native skill16.
    {456, 56, false}, // Native skill17.
    {467, 67, false}, // Native skill18.
    {0, 0, false}, // Native skill19.
    {489, 89, false}, // Native skill20.
    {0, 100, false}, // Native skill21.
    {0, 111, false}, // Native skill22.
    {0, 122, false}, // Native skill23.
    {220, 0, true}, // Native skill24.
    {0, 0, false}, // Native skill25.
    {220, 0, true}, // Native skill26.
    {0, 0, false}, // Native skill27.
    {220, 0, true}, // Native skill28.
    {220, 0, true}, // Native skill29.
    {0, 0, false}, // Native skill30.
    {220, 0, true}, // Native skill31.
    {0, 0, false}, // Native skill32.
    {0, 0, false}, // Native skill33.
    {0, 0, false}, // Native skill34.
    {0, 0, false}, // Native skill35.
    {0, 0, false}, // Native skill36.
    {0, 0, false}, // Native skill37.
    {220, 0, true}, // Native skill38.
    }};
    const auto actual = mm8::decodeCreationItems(mm8::Executable(Blob::fromFile(Path(path) / "MM8-Rel.exe")));
    for (int skill = 0; skill < 39; ++skill) {
        SCOPED_TRACE(skill);
        EXPECT_EQ(actual[skill].item, expected[skill].item);
        EXPECT_EQ(actual[skill].nativeSpell, expected[skill].nativeSpell);
        EXPECT_EQ(actual[skill].reagent, expected[skill].reagent);
    }
    // These six utility skills each contribute one bottle and one reagent roll. Alchemy itself is a no-grant row.
    for (int utility : {24, 26, 28, 29, 31, 38}) {
        EXPECT_EQ(actual[utility].item, 220) << utility;
        EXPECT_TRUE(actual[utility].reagent) << utility;
    }
    EXPECT_EQ(actual[37].item, 0);
    EXPECT_EQ(actual[37].nativeSpell, 0);
    EXPECT_FALSE(actual[37].reagent);
}

UNIT_TEST(MM8CreationItems, StartingKnownSpellsAndSeparateBooksKeepNativeIdentities) {
    struct StartingSpell {
        int knownNative;
        SpellId knownSemantic;
        int book;
        int bookNative;
        SpellId bookSemantic;
    };
    // Native grants know the first school spell and supply a separate book for the second. These are two owners:
    // 495F90 writes known byte406, while467F24 reads a book's known byte406+(item-400).
    // Earth and Dragon remain decoded mappings here, not claims of ordinary starting choices or Dragon creation.
    const std::array<StartingSpell, 11> spells = {{{1, SPELL_FIRE_TORCH_LIGHT, 401, 2, SPELL_FIRE_FIRE_BOLT},
        {12, SPELL_AIR_WIZARD_EYE, 412, 13, SPELL_AIR_FEATHER_FALL},
        {23, SPELL_WATER_AWAKEN, 423, 24, SPELL_WATER_POISON_SPRAY},
        {34, SPELL_EARTH_STUN, 434, 35, SPELL_EARTH_SLOW},
        {45, SPELL_SPIRIT_DETECT_LIFE, 445, 46, SPELL_SPIRIT_BLESS},
        {56, SPELL_MIND_TELEPATHY, 456, 57, SPELL_MIND_REMOVE_FEAR},
        {67, SPELL_BODY_CURE_WEAKNESS, 467, 68, SPELL_BODY_FIRST_AID},
        {89, SPELL_DARK_REANIMATE, 489, 90, SPELL_DARK_TOXIC_CLOUD},
        {100, SPELL_DARK_ELF_GLAMOUR, 0, 0, SPELL_NONE},
        {111, SPELL_VAMPIRE_LIFEDRAIN, 0, 0, SPELL_NONE}, {122, SPELL_DRAGON_FEAR, 0, 0, SPELL_NONE}}};
    for (const auto &spell : spells) {
        SCOPED_TRACE(spell.knownNative);
        EXPECT_EQ(mm8::engineSpell(spell.knownNative), spell.knownSemantic);
        EXPECT_EQ(mm8::nativeSpellNumber(spell.knownSemantic), spell.knownNative);
        if (spell.book) {
            EXPECT_EQ(mm8::nativeSpellbookSpell(static_cast<ItemId>(spell.book)), spell.bookNative);
            EXPECT_EQ(mm8::spellForSpellbook(static_cast<ItemId>(spell.book)), spell.bookSemantic);
            EXPECT_EQ(mm8::engineSpell(spell.bookNative), spell.bookSemantic);
            EXPECT_EQ(mm8::spellbookMastery(static_cast<ItemId>(spell.book)), MASTERY_NOVICE);
        }
    }
}
