#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ItemTint.h"

UNIT_TEST(MM8ItemTint, NativeHouseMaskKeepsOnlyBrokenUnidentifiedPriorityBehindItsOption) {
    for (bool fixed : {false, true}) {
        EXPECT_EQ(mm8::inventoryItemTint(GameTitle::MM8, fixed, true, true, false, false), fixed ? colorTable.Red : colorTable.Green);
        EXPECT_EQ(mm8::inventoryItemTint(GameTitle::MM8, fixed, true, true, true, false), colorTable.Red);
        EXPECT_EQ(mm8::inventoryItemTint(GameTitle::MM8, fixed, true, false, false, false), colorTable.Green);
        EXPECT_EQ(mm8::inventoryItemTint(GameTitle::MM8, fixed, true, false, true, false), std::nullopt);
    }
}

UNIT_TEST(MM8ItemTint, OtherContextsAndTitlesKeepTheirExistingHighlightRules) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8})
        for (bool fixed : {false, true})
            for (bool inHouse : {false, true}) {
                if (title == GameTitle::MM8 && inHouse)
                    continue;
                EXPECT_EQ(mm8::inventoryItemTint(title, fixed, inHouse, true, false, true), colorTable.Red);
                EXPECT_EQ(mm8::inventoryItemTint(title, fixed, inHouse, false, false, true), colorTable.Green);
                EXPECT_EQ(mm8::inventoryItemTint(title, fixed, inHouse, false, false, false), std::nullopt);
                EXPECT_EQ(mm8::inventoryItemTint(title, fixed, inHouse, false, true, true), std::nullopt);
            }
}
