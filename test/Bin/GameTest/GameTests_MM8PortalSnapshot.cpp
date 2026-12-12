#include "Testing/Game/GameTest.h"
#include "MM8ReadyPortalTestHelpers.h"
#include "Engine/Snapshots/MM8SessionHeader.h"

namespace rt = ready_portal_test;
namespace {
void sample(EngineController &game, bool held, bool dialogFix, bool saveFix, bool durable) {
    SCOPED_TRACE(fmt::format("held={} dialogFix={} saveFix={} durable={}", held, dialogFix, saveFix, durable));
    ASSERT_NO_FATAL_FAILURE(rt::caster(game));
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(dialogFix);
    engine->config->gameplay.FixMM8TownPortalAutosave.setValue(saveFix);
    const auto items = ore_test::ownedItems(*pParty);
    const int gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(rt::open(game, held));
    const auto opening = pParty->pCharacters[0].timeToRecovery;
    EXPECT_EQ(opening == 0_ticks, dialogFix);
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    ASSERT_NO_FATAL_FAILURE(rt::commit(game));
    EXPECT_EQ(pParty->pCharacters[0].mana, 80); // Both learned and funded native held sources pay20 only after the departure save.
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    if (!dialogFix) EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks); // Save-only zero never removes live opening recovery.
    if (durable) {
        const auto saved = fortune_test::saved("autosave.mm8");
        EXPECT_EQ(saved->header().mapName(), "out01.odm");
        EXPECT_EQ(saved->party().pCharacters[0].mana, 100);
        EXPECT_EQ(saved->party().pCharacters[0].timeToRecovery == 0_ticks, dialogFix || saveFix);
        EXPECT_EQ(saved->party().pPickedItem.itemId, ITEM_NULL); // Held source was consumed at opening, never refunded by snapshot policy.
        EXPECT_EQ(ore_test::ownedItems(saved->party()), items);
    }
}
} // namespace
GAME_TEST(MM8PortalSnapshot, SourcePaymentAndLiveRecoveryStayIndependentOfDialogAndSnapshotPolicies) {
    const bool dialog = engine->config->gameplay.FixMM8TownPortalRecovery.value();
    const bool save = engine->config->gameplay.FixMM8TownPortalAutosave.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TownPortalRecovery.setValue(dialog);
        engine->config->gameplay.FixMM8TownPortalAutosave.setValue(save));
    for (bool held : {false, true}) for (bool dialogFix : {true, false}) for (bool saveFix : {false, true}) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(sample(game, held, dialogFix, saveFix, false));
    }
}
GAME_TEST(MM8PortalSnapshotProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    // These eight actual saves establish the cross-product: default S29-on is already correct; O35 also covers native opening recovery.
    for (bool held : {true, false}) for (bool dialogFix : {true, false}) for (bool saveFix : {false, true}) {
        game.goToMainMenu();
        ASSERT_NO_FATAL_FAILURE(sample(game, held, dialogFix, saveFix, true));
    }
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true)); // Final fixed snapshot is native-opening learned source, then ordinary paid arrival.
}
GAME_TEST(MM8PortalSnapshotProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto fixed = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(fixed->party().pCharacters[0].timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "autosave.mm8", *fixed));
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(false);
    engine->config->gameplay.FixMM8TownPortalAutosave.setValue(false);
    ASSERT_NO_FATAL_FAILURE(rt::open(game, false));
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(rt::commit(game));
    const auto native = fortune_test::saved("autosave.mm8");
    EXPECT_GT(native->party().pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_EQ(native->party().pCharacters[0].mana, 100);
    EXPECT_EQ(pParty->pCharacters[0].mana, 80);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
}
GAME_TEST(MM8PortalSnapshotProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto native = fortune_test::saved("autosave.mm8");
    const auto bytes = Blob::copy(ufs->read("saves/autosave.mm8"));
    ASSERT_GT(native->party().pCharacters[0].timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "autosave.mm8", *native));
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    ASSERT_NO_FATAL_FAILURE(rt::wait(game)); // Actual clock recovery makes the retained native-off departure actionable again.
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true);
    engine->config->gameplay.FixMM8TownPortalAutosave.setValue(true);
    ASSERT_NO_FATAL_FAILURE(rt::open(game, false));
    ASSERT_NO_FATAL_FAILURE(rt::commit(game, 1)); // Same-map source guard still preserves the incoming departure file.
    EXPECT_EQ(pParty->pCharacters[0].mana, 80);
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), bytes.str());
}
