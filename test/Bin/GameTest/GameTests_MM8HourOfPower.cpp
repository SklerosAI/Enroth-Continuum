#include "Testing/Game/GameTest.h"
#include "MM8HourOfPowerTestHelpers.h"

GAME_TEST(MM8HourOfPower, NativeCompositeRetainsSourcesPowerWeakBranchAndReapplicationThroughActualSpellbook) {
    ASSERT_NO_FATAL_FAILURE(hour_of_power_test::exercise(game));
    const auto prior = hour_of_power_test::live(*pParty);
    // An earlier-ending weaker reapplication is still paid, but must not overwrite any accepted payload.
    (void)hour_of_power_test::castInput(game, 2, 7, MASTERY_MASTER);
    EXPECT_EQ(hour_of_power_test::live(*pParty), prior);
}
