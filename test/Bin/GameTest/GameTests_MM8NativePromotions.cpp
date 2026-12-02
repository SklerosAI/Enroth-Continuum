#include "Testing/Game/GameTest.h"

#include "MM8PromotionTestHelpers.h"

GAME_TEST(MM8NativePromotions, AuthoredInitialQuestHandlesOneThroughFiveOccupiedNativeMembers) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    for (size_t count = 1; count <= promotionRosterOrder.size(); ++count) {
        SCOPED_TRACE(count);
        createNativePromotionHero(game); // Fresh native world for each authored NPC, not a reused NPC/geometry cache.
        game.runGameRoutine([&] {
            initializePromotionSubjects(std::span(promotionRosterOrder).first(count));
            givePromotionItem();
        });
        enterAuthoredPromotionHouse(game);
        ASSERT_EQ(countPromotionItems(), 1);
        const auto before = snapshotPromotionSubjects();
        const auto time = pParty->GetPlayingTime();
        const auto gold = pParty->GetGold();
        pressPromotionChoice(game, initialPromotionTopic);
        assertInitialPromotionResult(before);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->GetGold(), gold);
        ASSERT_EQ(pParty->pCharacters.size(), count);
        for (size_t slot = 0; slot < count; ++slot)
            EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), promotionRosterOrder[slot]);
    }
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupExcludesFirstSlotAndDoesNotRepeatExperienceOrConsumeAnotherItem) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto initial = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(initial);
    game.goToGame();
    game.runGameRoutine([&] {
        // Later-progression fixture: two former honorary recipients now have native Knight identity. The authored
        // followup requires the new first member's award, but deliberately never promotes that first occupied slot.
        pParty->pCharacters.rosterAt(12).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{12, 28, 0, 7, 49});
        pParty->setActiveCharacterIndex(0);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    ASSERT_EQ(countPromotionItems(), 1);
    const auto before = snapshotPromotionSubjects();
    const auto time = pParty->GetPlayingTime();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool targeted = slot && *slot > 0;
        const bool knight = targeted && before[roster].classType == CLASS_MM8_KNIGHT;
        assertPromotionSubject(roster, before[roster], knight ? CLASS_MM8_CHAMPION : before[roster].classType, 0,
            before[roster].promoted || knight, before[roster].honorary || (targeted && !knight));
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(12).classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).classType, CLASS_MM8_CHAMPION);
    EXPECT_EQ(countPromotionItems(), 1);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    game.goToGame();
    enterAuthoredPromotionHouse(game);
    const auto repeated = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < repeated.size(); ++roster)
        assertPromotionSubject(roster, repeated[roster], repeated[roster].classType, 0,
            repeated[roster].promoted, repeated[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, HiddenOfferAndChangedHandInItemRefuseWithoutQuestRewards) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::span(promotionRosterOrder).first(2));
        pParty->_questBits.reset(visiblePromotionTopic);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    EXPECT_TRUE(promotionChoiceButton().empty());
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    pParty->_questBits.set(visiblePromotionTopic);
    enterAuthoredPromotionHouse(game);
    ASSERT_FALSE(promotionChoiceButton().empty());
    // The offer was drawn while the item existed. Remove it before the real topic input is dispatched; the native
    // item predicate must be re-read, without relying on a cached eligibility or claiming a custom quest transaction.
    game.runGameRoutine([&] {
        for (auto &character : pParty->pCharacters)
            if (auto item = character.inventory.find(promotionItem))
                character.inventory.take(item);
    });
    ASSERT_EQ(countPromotionItems(), 0);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_TRUE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] { givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(before);
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupRechecksFirstMemberAwardBeforeChangingLaterKnights) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] {
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(promotionAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(honoraryAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[2]).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, CompatibilityModeReproducesOriginalEmptySlotRosterZeroRewardsInThePort) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(false);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::array<size_t, 1>{0});
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    // GOG dispatcher byte research establishes this fallback. This test executes our port, not the original game.
    // The first block promotes storage0. Four absent fixed slots subsequently treat that same Champion as honorary.
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], roster == 0 ? CLASS_MM8_CHAMPION : before[roster].classType,
            roster == 0 ? 50000 + 4 * 35000 : 0, before[roster].promoted || roster == 0, before[roster].honorary || roster == 0);
    EXPECT_EQ(countPromotionItems(), 0);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}
