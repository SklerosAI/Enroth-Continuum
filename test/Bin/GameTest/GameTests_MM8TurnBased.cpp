#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"

#include "Utility/ScopeGuard.h"

static void createTurnBasedHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    // Keep the queue fixture about occupied character slots, with no nearby actors competing for turns.
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Disabled;
    });
}

static std::vector<int> queuedCharacters() {
    std::vector<int> result;
    for (const TurnBased_QueueElem &entry : pTurnEngine->pQueue)
        if (entry.uPackedID.type() == OBJECT_Character)
            result.push_back(entry.uPackedID.id());
    std::ranges::sort(result);
    return result;
}

static void advanceToMovement(EngineController &game) {
    for (int i = 0; i < 200 && pTurnEngine->turn_stage != TE_MOVEMENT; ++i) {
        if (pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery)
            game.pressAndReleaseKey(PlatformKey::KEY_B); // Ordinary Pass advances each occupied member's turn.
        game.tick();
    }
    ASSERT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
}

GAME_TEST(MM8TurnBased, SoloEnterPassAndExitUseOnlyTheOccupiedCharacter) {
    // Pressing Enter with the ordinary input-created protagonist indexed empty slots 1 through 3 and threw.
    createTurnBasedHero(game);
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    auto mode = tapes.custom([] { return pParty->bTurnBasedModeOn; });
    auto queue = tapes.custom(&queuedCharacters);
    test.startTaping();
    game.tick(); // Record the initial real-time state before Enter is processed.
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(queuedCharacters(), std::vector<int>{0});
    advanceToMovement(game); // Exercises StartTurn's occupied-member refresh as well as the initial queue.
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    EXPECT_EQ(queuedCharacters(), std::vector<int>{0});
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    test.stopTaping();
    EXPECT_FALSE(mode.front());
    EXPECT_FALSE(mode.back());
    EXPECT_CONTAINS(mode, true);
    EXPECT_EQ(queue.back(), std::vector<int>{});
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(pTurnEngine->turn_stage, TE_NONE);
}

GAME_TEST(MM8TurnBased, FiveOccupiedSlotsKeepStableQueueIdentityAcrossRounds) {
    createTurnBasedHero(game);
    // A capacity fixture deliberately maps nonadjacent roster records to five occupied slots. Creation and
    // Enter/Pass/exit remain real input. This test makes no claim about recruitment transactions.
    constexpr std::array<size_t, 5> roster = {0, 49, 7, 12, 28};
    pParty->pCharacters.setActiveRosterIds(roster);
    for (size_t i = 1; i < roster.size(); ++i)
        GameUI_ReloadPlayerPortraits(i, pParty->pCharacters[i].uCurrentFace);
    for (Character &character : pParty->pCharacters) {
        ASSERT_TRUE(character.CanAct());
        character.timeToRecovery = 0_ticks; // All five take the initial recovery-ranking path.
    }
    const std::vector<int> allSlots = {0, 1, 2, 3, 4};
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(queuedCharacters(), allSlots);
    advanceToMovement(game);
    EXPECT_EQ(queuedCharacters(), allSlots);

    // StartTurn must put the fifth occupied slot back into a refreshed queue too. Removing just this entry
    // models a missing participant at a round boundary without creating or overwriting any roster record.
    game.runGameRoutine([] {
        std::erase_if(pTurnEngine->pQueue, [](const TurnBased_QueueElem &entry) {
            return entry.uPackedID == Pid::character(4);
        });
        pTurnEngine->StartTurn();
    });
    EXPECT_EQ(queuedCharacters(), allSlots);
    advanceToMovement(game);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
    EXPECT_TRUE(pTurnEngine->pQueue.empty());
    for (size_t i = 0; i < roster.size(); ++i)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(i), roster[i]);

    // The queue contract resumes in real time. Acknowledge the native10:00 greeting as explicit component setup;
    // two ordinary combat rounds do not themselves advance the09:00 start to that daily timer.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    // An incapacitated earlier slot must not shift the fifth member's recovery owner down to queue index 3.
    pParty->pCharacters[1].conditions.set(CONDITION_UNCONSCIOUS, Time::fromTicks(1));
    pParty->pTurnBasedCharacterRecoveryTimes.fill(321_ticks);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(queuedCharacters(), (std::vector<int>{0, 2, 3, 4}));
    EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[1], 321_ticks);
    EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[4], 0_ticks);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
    EXPECT_TRUE(pTurnEngine->pQueue.empty());
}

GAME_TEST(MM8TurnBased, EnterInTheMainMenuDoesNotReachTheNewGame) {
    // Enter pressed in the main menu took effect in the game once a new game started.
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    auto mode = tapes.turnBasedMode();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_EQ(menu, tape(MENU_MAIN));
    ASSERT_NO_FATAL_FAILURE(createTurnBasedHero(game));
    EXPECT_EQ(mode, tape(false));
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // In the game Enter switches to turn-based mode.
    game.tick();
    test.stopTaping();
    EXPECT_EQ(mode, tape(false, true));
}

GAME_TEST(MM8TurnBased, OnlyTheMemberWhoseTurnItIsReadsAScroll) {
    // In turn-based mode a member waiting for another member's turn could read a spell scroll.
    AnyConfigEntry *readers = engine->config->gameplay.entry("fix_mm8_inactive_scroll_readers");
    const std::string initial = readers ? readers->string() : "";
    MM_AT_SCOPE_EXIT(if (readers) readers->setString(initial));
    constexpr ItemId featherFall = static_cast<ItemId>(312);
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        if (readers)
            readers->setString(fix ? "true" : "false");
        auto status = tapes.statusBar();
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto feather = tapes.custom([] { return pParty->FeatherFallActive(); });
        ASSERT_NO_FATAL_FAILURE(createTurnBasedHero(game));
        ASSERT_EQ(mm8::spellForScroll(featherFall), SPELL_AIR_FEATHER_FALL);
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 7});
        GameUI_ReloadPlayerPortraits(1, pParty->pCharacters[1].uCurrentFace);
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_TRUE(pParty->bTurnBasedModeOn);
        for (int frame = 0; frame < 200 && (pTurnEngine->turn_stage != TE_ATTACK || !pParty->hasActiveCharacter()); ++frame)
            game.tick();
        ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
        ASSERT_TRUE(pParty->hasActiveCharacter());
        const int turn = pParty->activeCharacterIndex();
        const int waiting = 1 - turn;
        for (int frame = 0; frame < 10 && pParty->pCharacters[waiting].timeToRecovery > 0_ticks; ++frame)
            game.tick(); // The round opens and the queue counts down to the first member's turn.
        ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
        ASSERT_EQ(pParty->activeCharacterIndex(), turn);
        ASSERT_EQ(pParty->pCharacters[waiting].timeToRecovery, 0_ticks); // One initiative step behind shows as no recovery.
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, featherFall, std::to_underlying(ITEM_IDENTIFIED));
        pParty->setHoldingItem(scroll);
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(waiting) + Pointi(31, 40));
        game.tick(2); // A scroll that was read casts on the next frame.
        test.stopTaping();
        if (fix) {
            EXPECT_EQ(held, tape(ITEM_NULL, featherFall));
            EXPECT_EQ(feather, tape(false));
            EXPECT_CONTAINS(status, "That player is not active");
        } else {
            EXPECT_EQ(held, tape(ITEM_NULL, featherFall, ITEM_NULL));
            EXPECT_EQ(feather, tape(false, true));
            EXPECT_MISSES(status, "That player is not active");
        }
    }
}
