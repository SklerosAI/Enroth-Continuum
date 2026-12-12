#include "Testing/Game/GameTest.h"
#include "MM8ItemContinuationTestHelpers.h"

namespace it = item_continuation_test;

GAME_TEST(MM8ItemContinuationProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(it::create(game));
    ASSERT_NO_FATAL_FAILURE(it::harden(game));
    ASSERT_NO_FATAL_FAILURE(it::recharge(game));
    ASSERT_NO_FATAL_FAILURE(it::permanent(game, true));
    const auto owned = ore_test::ownedItems(*pParty);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(ore_test::ownedItems(saved->party()), owned);
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
}

GAME_TEST(MM8ItemContinuationProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved)); // Pre-event raw item/mana/recovery equality.
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
    const auto before = ore_test::ownedItems(*pParty);
    game.runGameRoutine([&] { pParty->pCharacters.rosterAt(0).ItemsPotionDmgBreak(0); });
    EXPECT_EQ(ore_test::ownedItems(*pParty), before); // Same already-broken ordinary controls; hardening remains effective.
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::potionWandTag));
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::spellWandTag));
    for (const auto &[id, stat] : it::permanentPotions) {
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 0, id, stat, true, false)); // Native-off repeat consumes without another50.
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 7, id, stat, true, true)); // Same saved receipt, GrayFace keeps this source.
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 11, id, stat, false, true)); // Independent retained recipient still gains50.
    }
    const auto continued = ore_test::ownedItems(*pParty);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    EXPECT_EQ(ore_test::ownedItems(next->party()), continued);
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*next));
}

GAME_TEST(MM8ItemContinuationProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 5);
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->maxCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->numCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->maxCharges, 9);
    pack_test::setOrder(std::array<size_t, 4>{11, 28, 49, 0}, 3); // Retained7 inactive on this fresh load.
    for (const auto &[id, stat] : it::permanentPotions) {
        EXPECT_TRUE(pParty->pCharacters.rosterAt(7)._pureStatPotionUsed[stat]);
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 11, id, stat, true, true));
    }
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::potionWandTag));
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 4);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
