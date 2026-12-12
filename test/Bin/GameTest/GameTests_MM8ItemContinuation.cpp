#include "Testing/Game/GameTest.h"
#include "MM8ItemContinuationTestHelpers.h"

namespace it = item_continuation_test;

GAME_TEST(MM8ItemContinuation, HardeningInputSurvivesTheRealBreakAllConsumerWithNativeRefusalComparison) {
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(it::create(game));
        ASSERT_NO_FATAL_FAILURE(it::harden(game));
        ASSERT_NO_FATAL_FAILURE(it::hardeningRefusal(game, fixed));
        ASSERT_NO_FATAL_FAILURE(it::hardenArtifact(game, true));
        ASSERT_NO_FATAL_FAILURE(it::hardenArtifact(game, false));
    }
}

GAME_TEST(MM8ItemContinuation, PotionAndBookRechargeLowerFullWandsConserveRefusalsAndFeedActualWandInput) {
    ASSERT_NO_FATAL_FAILURE(it::create(game));
    ASSERT_NO_FATAL_FAILURE(it::recharge(game));
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 6);
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->maxCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->numCharges, 8);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->maxCharges, 9);
}

GAME_TEST(MM8ItemContinuation, SevenPermanentPotionsUseIndependentRetainedReceiptsAndNativeRepeatComparison) {
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(it::create(game));
        ASSERT_NO_FATAL_FAILURE(it::permanent(game, fixed));
    }
}
