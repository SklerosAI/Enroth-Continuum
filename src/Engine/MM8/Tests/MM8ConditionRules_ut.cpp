#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8ConditionRules.h"

UNIT_TEST(MM8ConditionRules, NativeConditionDispatchUsesItsOwnEquipmentIdentities) {
    for (int condition = 0; condition <= 17; ++condition)
        for (int id = 1; id <= 802; ++id) {
            // Independent condition-number dispatch493735 and equipment comparisons493465..493646.
            const bool expected = (condition == 2 && (id == 518 || id == 534)) ||
                (condition == 3 && (id == 534 || id == 537)) ||
                ((condition >= 6 && condition <= 11) && id == 511) ||
                (condition == 12 && (id == 511 || id == 534)) || (condition == 15 && id == 534);
            EXPECT_EQ(mm8::artifactProtectsCondition(static_cast<ItemId>(id), static_cast<Condition>(condition)), expected)
                << condition << ':' << id;
        }
    for (int condition = 0; condition <= 17; ++condition)
        EXPECT_EQ(mm8::isPoisonCondition(static_cast<Condition>(condition)), condition == 6 || condition == 8 || condition == 10);
}
