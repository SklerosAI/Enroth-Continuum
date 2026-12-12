#include <array>
#include <utility>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8AgeStats.h"

namespace {
mm8::CombatRules nativeAgeFixture() {
    mm8::CombatRules rules;
    // Independently checked owned 1.0 0x500088/0x500098 and first-above selector 0x48FD79.
    rules.ageThresholds = {50, 100, 150, 65535};
    rules.ageStatPercent[0] = {100, 75, 40, 10};
    rules.ageStatPercent[1] = {100, 150, 100, 10};
    return rules;
}
} // namespace

UNIT_TEST(MM8AgeStats, ExactBirthdayUsesFirstUpperThresholdAndNativeTerminalFallback) {
    const auto rules = nativeAgeFixture();
    for (const auto &[age, percent] : std::array{std::pair{-1, 100}, std::pair{49, 100}, std::pair{50, 75}, std::pair{99, 75},
                                               std::pair{100, 40}, std::pair{149, 40}, std::pair{150, 10},
                                               std::pair{65534, 10}, std::pair{65535, 100}}) {
        SCOPED_TRACE(age);
        EXPECT_EQ(mm8::ageStatPercent(rules, ATTRIBUTE_MIGHT, age), percent);
    }
    EXPECT_EQ(mm8::ageStatPercent(rules, ATTRIBUTE_INTELLIGENCE, 50), 150);
    EXPECT_EQ(mm8::ageStatPercent(rules, ATTRIBUTE_INTELLIGENCE, 100), 100);
}

UNIT_TEST(MM8AgeStats, AgeTruncatesBeforeConditionWithSignedNativeOperands) {
    auto rules = nativeAgeFixture();
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 50, 101, 200), 150); // Not combined float151.
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 50, -101, 200), -150); // Both divisions truncate toward zero.
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_INTELLIGENCE, 50, 101, 10), 15);
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 100, 101, 200), 80);
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 150, 101, 200), 20);
    rules.ageStatPercent[0][1] = 63; // A copied selected owner is authoritative, not a hardcoded global table.
    EXPECT_EQ(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 50, 101, 200), 126);
    EXPECT_THROW(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_HEALTH, 50, 101, 100), std::invalid_argument);
    EXPECT_THROW(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 50, 32768, 100), std::invalid_argument);
    EXPECT_THROW(mm8::statAfterAgeAndCondition(rules, ATTRIBUTE_MIGHT, 50, 101, 256), std::invalid_argument);
}
