#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8StatCondition.h"

namespace {
mm8::CombatRules nativeConditionFixture() {
    mm8::CombatRules rules;
    // Independently checked owned 1.0 table 0x4FFFB0 and first-match getter 0x48FD30..0x48FD76.
    rules.conditionOrder = {16, 15, 14, 17, 13, 2, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 1, 0};
    for (auto &row : rules.conditionStatPercent)
        row.fill(100);
    rules.conditionStatPercent[0][11] = 10;
    rules.conditionStatPercent[0][10] = 25;
    return rules;
}
} // namespace

UNIT_TEST(MM8StatCondition, RawNativePriorityChoosesOneConditionAndOnePercentage) {
    auto rules = nativeConditionFixture();
    std::array<bool, 18> conditions{};
    auto has = [&](Condition condition) { return conditions[std::to_underlying(condition)]; };
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_GOOD);
    EXPECT_EQ(mm8::actualStatConditionPercent(rules, ATTRIBUTE_MIGHT, has), 100);
    conditions[1] = conditions[10] = conditions[11] = true; // Weak + severe Poison + severe Disease.
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_DISEASE_SEVERE);
    EXPECT_EQ(mm8::actualStatConditionPercent(rules, ATTRIBUTE_MIGHT, has), 10); // Native Disease10% wins once over Poison25%, never multiplying.
    conditions[11] = false;
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_POISON_SEVERE);
    EXPECT_EQ(mm8::actualStatConditionPercent(rules, ATTRIBUTE_MIGHT, has), 25);
    conditions[10] = false;
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_WEAK);
    EXPECT_EQ(mm8::actualStatConditionPercent(rules, ATTRIBUTE_MIGHT, has), 100);
}

UNIT_TEST(MM8StatCondition, NativeDeathPetrifyZombieOrderAndNeutralColumnRemainOwned) {
    auto rules = nativeConditionFixture();
    std::array<bool, 18> conditions{};
    auto has = [&](Condition condition) { return conditions[std::to_underlying(condition)]; };
    for (int raw : {14, 15, 17}) conditions[raw] = true;
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_PETRIFIED);
    conditions[16] = true;
    EXPECT_EQ(mm8::actualStatCondition(rules, has), CONDITION_ERADICATED);
    conditions.fill(false);
    rules.conditionStatPercent[6][18] = 90;
    EXPECT_EQ(mm8::actualStatConditionPercent(rules, ATTRIBUTE_LUCK, has), 90); // Selected copied neutral column, no hardcoded 100.
    EXPECT_THROW(mm8::actualStatConditionPercent(rules, ATTRIBUTE_HEALTH, has), std::invalid_argument);
    rules.conditionOrder[0] = 18;
    EXPECT_THROW(mm8::actualStatCondition(rules, has), std::invalid_argument);
}
