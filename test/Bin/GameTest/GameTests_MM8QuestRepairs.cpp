#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/Decoration.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace qr = quest_repairs_test;

void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static void clickDecorationEvent(EngineController &game, int eventId) {
    const auto found = std::ranges::find(pLevelDecorations, eventId, &LevelDecoration::uEventID);
    ASSERT_NE(found, pLevelDecorations.end());
    const int decoration = std::distance(pLevelDecorations.begin(), found);
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(300, 0, 0), 180}, std::pair{Vec3f(-300, 0, 0), 0},
             std::pair{Vec3f(0, 300, 0), 270}, std::pair{Vec3f(0, -300, 0), 90}}) {
        game.teleportTo(engine->_currentLoadedMapId, found->vPosition + offset, yaw);
        try {
            game.pointMouseAtDecoration(decoration);
        } catch (const Exception &) {
            continue;
        }
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    FAIL() << "Cannot point at the decoration with event " << eventId;
}

static void beginSecretPerception(EngineController &game, AnyConfigEntry *secret, bool fixed) {
    if (secret)
        secret->setString(fixed ? "true" : "false");
    MM7_LoadLods(); // Map scripts are patched as each map loads.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
}

static void reloadGlobalEvents() {
    MM7_LoadLods();
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
}

static void enterSmugglersCove(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(qr::enterCove(game));
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d07.blv"));
}

static bool hostileCoveGuard() {
    // The Cove's map reload turns groups 8, 10 and 11 hostile or calm.
    return std::ranges::any_of(pActors, [](const Actor &actor) {
        return (actor.group == 8 || actor.group == 10 || actor.group == 11) && actor.aiState != Removed &&
            actor.aiState != Disabled && actor.hp > 0 && (actor.attributes & ACTOR_AGGRESSOR);
    });
}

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

GAME_TEST(MM8BlackmailWererats, HandingInTheLetterCalmsTheCove) {
    // Smuggler's Cove guards stayed hostile after the Blackmail hand-in if the party had once left them hostile.
    constexpr ItemId letter = static_cast<ItemId>(742);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8BlackmailWererats.setValue(true);
        reloadGlobalEvents();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8BlackmailWererats.setValue(fixed);
        reloadGlobalEvents();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Leaving while the guards are hostile is what they hold against the party.
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(0).inventory, letter));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 201));
        pressSpace(game);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 4));
        auto letters = tapes.totalItemCount(letter);
        auto handedIn = tapes.questBit(static_cast<QuestBit>(10));
        auto grudge = tapes.questBit(static_cast<QuestBit>(231));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
        test.stopTaping();
        EXPECT_EQ(letters, tape(1, 0));
        EXPECT_EQ(handedIn, tape(false, true));
        EXPECT_EQ(grudge, fixed ? tape(true, false) : tape(true));
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        auto hostile = tapes.custom([] { return hostileCoveGuard(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(hostile, tape(!fixed));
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

GAME_TEST(MM8SecretPerception, IslandStashChecksPerceptionRatherThanRepair) {
    // Outdoor secret stashes checked Repair instead of Perception.
    AnyConfigEntry *secret = engine->config->gameplay.entry("fix_mm8_secret_perception");
    const std::string initial = secret ? secret->string() : "";
    MM_AT_SCOPE_EXIT({
        if (secret)
            secret->setString(initial);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        for (const auto &[skill, other] : {std::pair{SKILL_PERCEPTION, SKILL_REPAIR}, std::pair{SKILL_REPAIR, SKILL_PERCEPTION}}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(skill == SKILL_PERCEPTION);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, secret, fixed));
            ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
            auto &hero = pParty->pCharacters.rosterAt(0);
            hero.setSkillValue(skill, CombinedSkillValue(3, MASTERY_NOVICE)); // The stash asks for rank 3.
            hero.setSkillValue(other, CombinedSkillValue::none());
            auto items = tapes.mapItemCount();
            auto found = tapes.questBit(static_cast<QuestBit>(270));
            test.startTaping();
            game.tick(); // Record the initial state.
            ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 494));
            test.stopTaping();
            const bool expected = fixed ? skill == SKILL_PERCEPTION : skill == SKILL_REPAIR;
            EXPECT_EQ(items.size(), expected ? 2 : 1);
            EXPECT_EQ(found, expected ? tape(false, true) : tape(false));
        }
    }
}

GAME_TEST(MM8SecretPerception, StashMarksItselfFoundRatherThanItsNeighbour) {
    // A secret stash marked a different stash as found, so it could be looted again and the other one never.
    AnyConfigEntry *secret = engine->config->gameplay.entry("fix_mm8_secret_perception");
    const std::string initial = secret ? secret->string() : "";
    MM_AT_SCOPE_EXIT({
        if (secret)
            secret->setString(initial);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, secret, fixed));
        game.teleportTo(pMapTable->GetMapInfo("out03.odm"), Vec3f(), 0);
        for (Skill skill : {SKILL_PERCEPTION, SKILL_REPAIR}) // The stash asks for rank 7 of Perception, or of Repair before the fix.
            pParty->pCharacters.rosterAt(0).setSkillValue(skill, CombinedSkillValue(7, MASTERY_NOVICE));
        auto items = tapes.mapItemCount();
        auto own = tapes.questBit(static_cast<QuestBit>(275));
        auto neighbour = tapes.questBit(static_cast<QuestBit>(276));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 496));
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 496));
        test.stopTaping();
        EXPECT_EQ(items.size(), fixed ? 2 : 3);
        EXPECT_EQ(own, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(neighbour, fixed ? tape(false) : tape(false, true));
    }
}

GAME_TEST(MM8EventSkills, IslandStashComparesPerception) {
    // Event scripts couldn't read the Perception skill, so a stash that asks for Perception never opened.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8EventSkills.setValue(true));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, nullptr, true));
        config.FixMM8EventSkills.setValue(fixed);
        ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
        pParty->pCharacters.rosterAt(0).setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(3, MASTERY_NOVICE)); // The stash asks for rank 3.
        auto items = tapes.mapItemCount();
        auto found = tapes.questBit(static_cast<QuestBit>(270));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 494));
        test.stopTaping();
        EXPECT_EQ(items.size(), fixed ? 2 : 1);
        EXPECT_EQ(found, fixed ? tape(false, true) : tape(false));
    }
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
