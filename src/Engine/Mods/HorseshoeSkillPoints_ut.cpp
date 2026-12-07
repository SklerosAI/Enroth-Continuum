#include "Testing/Unit/UnitTest.h"

#include "Engine/Mods/HorseshoeSkillPoints.h"

UNIT_TEST(HorseshoeSkillPoints, DefaultEnabledOnlyForMM6AndMM7) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_TRUE(horseshoe::skillPointChoiceEnabled(title, nullptr));
        EXPECT_TRUE(horseshoe::skillPointChoiceEnabled(title, "1"));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, "0"));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, ""));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, "true"));
    }
    for (const char *flag : {static_cast<const char *>(nullptr), "0", "1"})
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(GameTitle::MM8, flag));
}
