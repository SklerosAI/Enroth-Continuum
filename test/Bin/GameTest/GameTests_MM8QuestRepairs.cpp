#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"

namespace qr = quest_repairs_test;

GAME_TEST(MM8HeartDeparture, ActualNativeHeartPickupAndPortalExitGrantTheSameOnceOnlyRewardWithoutConsumingTheHeart) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (const auto &heart : qr::hearts) {
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(heart.dungeon);
            SCOPED_TRACE(fixed);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(qr::begin(game, fixed));
            ASSERT_NO_FATAL_FAILURE(qr::recipientFixture());
            const auto initialXp = qr::experience(*pParty);
            const auto inactiveXp = pParty->pCharacters.rosterAt(3).experience;
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // No Heart: the new leave callback must award nothing.
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 0));
            EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(heart.claimed)]);
            ASSERT_NO_FATAL_FAILURE(qr::takeHeart(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, fixed ? 100000 : 0));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, fixed));
            // The ordinary Castle doorway reaches the outer Plane; its original leave reward remains authoritative.
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::ordinaryHeartExit(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 100000));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, true));
            // Already-claimed control: revisit the same native Castle with the retained Heart and leave through magic.
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 100000));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, true));
            EXPECT_EQ(pParty->pCharacters.rosterAt(3).experience, inactiveXp);
        }
    }
}

GAME_TEST(MM8GuardReload, EarnedAggressionSurvivesActualCoveDepartureAndReentryWhileNativeReloadClearsIt) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game, true, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(false));
        const auto timer = pParty->PartyTimes.CounterEventValues[5];
        const auto owned = ore_test::ownedItems(*pParty);
        const auto xp = pParty->pCharacters.rosterAt(0).experience;
        const int gold = pParty->GetGold();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Already-calm control, no invented elapsed-month or crime receipt.
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(false));
        EXPECT_EQ(engine->_persistentVariables.mapVars[9], 0);
        EXPECT_EQ(pParty->PartyTimes.CounterEventValues[5], timer);
        const int victim = qr::guard();
        const MonsterId nativeId = pActors[victim].monsterInfo.id;
        const int nativeGroup = pActors[victim].group;
        const int nativeMaxHp = pActors[victim].monsterInfo.hp;
        ASSERT_NO_FATAL_FAILURE(qr::hitGuard(game));
        ASSERT_LT(pActors[victim].hp, nativeMaxHp);
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        EXPECT_EQ(qr::guard(), victim);
        EXPECT_EQ(pActors[victim].monsterInfo.id, nativeId);
        EXPECT_EQ(pActors[victim].group, nativeGroup);
        EXPECT_EQ(pActors[victim].monsterInfo.hp, nativeMaxHp);
        EXPECT_EQ(pActors[victim].hp, nativeMaxHp); // Ordinary entry initializes living native actors at full HP.
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(fixed));
        ASSERT_NO_FATAL_FAILURE(qr::observeGuardAI(game, fixed));
        EXPECT_EQ(pParty->PartyTimes.CounterEventValues[5], timer);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, xp);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
}

GAME_TEST(MM8DragonHuntingTopic, NativeCampDepartureBindsOnlyTheEligibleRelocatedNpcAndHisActualDialogueRemainsInformational) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game, true, true, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, fixed));
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, fixed));
    }
    test.prepareForNextTest();
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, true, false)); // Native unmet prerequisite keeps the NPC/topic unchanged.
}

GAME_TEST(MM8QuestRepairs, DISABLED_NativeQuestCapture) {
    const char *path = std::getenv("ENROTH_MM8_QUEST_REPAIRS_CAPTURE");
    if (!path)
        GTEST_SKIP() << "ENROTH_MM8_QUEST_REPAIRS_CAPTURE is not set";
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::string stem = std::string(path).substr(0, std::string(path).size() - 4);
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, true, false));
    writeOffscreenCapture((stem + "-topic.png").c_str(), drawOffscreenGameFrame(game, true));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
    ASSERT_NO_FATAL_FAILURE(qr::hitGuard(game));
    writeOffscreenCapture((stem + "-guard.png").c_str(), drawOffscreenGameFrame(game));
}
