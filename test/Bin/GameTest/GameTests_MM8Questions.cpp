#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Spells/Spells.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Timer.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static void createQuestionHero(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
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
    game.tick(11);
    game.goToGame();
}

static EvtProgram syntheticQuestionProgram(int prompt = 1, int first = 0, int second = 1) {
    // Explicit synthetic integration fixture. Real endgame/NPC/world acceptance uses the untouched native program
    // in MM8NativeQuestions. This program makes the selected branch observable without native quest/reward coupling.
    EvtProgram result;
    EvtInstruction question(EVENT_InputString);
    question.gameTitle = GameTitle::MM8;
    question.data.question_descr = {prompt, first, second};
    question.target_step = 3;
    result.add(500, question);
    EvtInstruction wrong(EVENT_Set);
    wrong.gameTitle = GameTitle::MM8;
    wrong.step = 1;
    wrong.data.variable_descr = {VAR_MapPersistentVariable_0, 11};
    result.add(500, wrong);
    EvtInstruction end(EVENT_Exit);
    end.gameTitle = GameTitle::MM8;
    end.step = 2;
    result.add(500, end);
    auto right = wrong;
    right.step = 3;
    right.data.variable_descr.value = 22;
    result.add(500, right);
    end.step = 4;
    result.add(500, end);
    return result;
}

template<class Check>
static void withQuestionFixture(EngineController &game, Check check) {
    createQuestionHero(game);
    const auto originalMap = engine->_localEventMap;
    const auto originalGlobal = engine->_globalEventMap;
    const auto originalStrings = engine->_levelStrings;
    const auto originalPrompt = pNPCTopics[0].pText;
    const int originalVariable = engine->_persistentVariables.mapVars[0];
    ScopeGuard restore([&] {
        // Refuse to run an unfinished fixture continuation during failure cleanup.
        if (pGUIWindow_BranchlessDialogue) {
            pGUIWindow_BranchlessDialogue.reset();
            current_screen_type = SCREEN_GAME;
            animTimer->setPaused(false);
            gameTimer->setPaused(false);
        }
        engine->_localEventMap = originalMap;
        engine->_globalEventMap = originalGlobal;
        engine->_levelStrings = originalStrings;
        pNPCTopics[0].pText = originalPrompt;
        engine->_persistentVariables.mapVars[0] = originalVariable;
    });
    engine->_localEventMap = syntheticQuestionProgram();
    engine->_globalEventMap = syntheticQuestionProgram();
    engine->_levelStrings = {"ALPHA", "beta"};
    pNPCTopics[0].pText = "Owned question?";
    check();
}

static void openSyntheticQuestion(EngineController &game, EvtSource source = EVT_SOURCE_MAP) {
    game.runGameRoutine([&] {
        engine->_persistentVariables.mapVars[0] = 0;
        runEvent(EvtContext(source, 500));
    });
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
    ASSERT_NE(pGUIWindow_BranchlessDialogue->mm8Question(), nullptr);
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
}

static void typeQuestionText(EngineController &game, std::string_view text) {
    for (char c : text) {
        if (c == ' ') {
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        } else {
            ASSERT_TRUE(c >= 'a' && c <= 'z');
            game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_A) + c - 'a'));
        }
    }
    game.tick();
}

static void submitQuestion(EngineController &game, PlatformKey key = PlatformKey::KEY_RETURN) {
    game.pressAndReleaseKey(key);
    game.tick(2);
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Questions, NativeMatchingAndEscapeChooseExactlyOneBranch) {
    withQuestionFixture(game, [&] {
        struct Scenario { const char *input; bool escape; int result; };
        const std::array scenarios = {
            Scenario{"alpha", false, 22}, Scenario{"beta", false, 22}, Scenario{"alpha ", false, 11},
            Scenario{" alpha", false, 11}, Scenario{"wrong", false, 11}, Scenario{"", false, 11},
            Scenario{"alpha", true, 11}
        };
        for (const auto &scenario : scenarios) {
            SCOPED_TRACE(scenario.input);
            openSyntheticQuestion(game);
            typeQuestionText(game, scenario.input);
            ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG); // Typing never acts as PressAnyKey.
            submitQuestion(game, scenario.escape ? PlatformKey::KEY_ESCAPE : PlatformKey::KEY_RETURN);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], scenario.result);
            game.tick(2);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], scenario.result);
        }
    });
}

GAME_TEST(MM8Questions, CopiesNpcPromptAndCurrentMapAnswersForBothEventSources) {
    withQuestionFixture(game, [&] {
        for (EvtSource source : {EVT_SOURCE_MAP, EVT_SOURCE_GLOBAL}) {
            engine->_levelStrings = {"ALPHA", "beta"};
            pNPCTopics[0].pText = "Owned question?";
            openSyntheticQuestion(game, source);
            pNPCTopics[0].pText = "Changed source prompt";
            engine->_levelStrings = {"changed", "other"};
            const auto *owned = pGUIWindow_BranchlessDialogue->mm8Question();
            ASSERT_NE(owned, nullptr);
            EXPECT_EQ(owned->question, "Owned question?");
            EXPECT_EQ(owned->answer1, "ALPHA");
            EXPECT_EQ(owned->answer2, "beta");
            typeQuestionText(game, "alpha");
            submitQuestion(game);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], 22);
        }
    });
}

GAME_TEST(MM8Questions, SeparateBodyAndInputRowKeepFifteenCharacterLimitAndBackspace) {
    withQuestionFixture(game, [&] {
        engine->_levelStrings[0] = std::string(15, 'a');
        openSyntheticQuestion(game);
        auto textTape = tapes.drawnTexts();
        test.startTaping();
        typeQuestionText(game, std::string(16, 'a'));
        test.stopTaping();
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), std::string(15, 'a'));
        const auto texts = textTape.flatten();
        EXPECT_CONTAINS(texts.map([](const DrawnText &text) { return text.text; }), "Owned question?");
        EXPECT_CONTAINS(texts, (DrawnText{std::string(15, 'a'), colorTable.White, {13, 368}}));
        game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
        game.tick();
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), std::string(14, 'a'));
        typeQuestionText(game, "a");
        submitQuestion(game);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 22);
    });
}

GAME_TEST(MM8Questions, MalformedResourceIndexesRefuseBeforeOwningInputOrRunningEitherBranch) {
    withQuestionFixture(game, [&] {
        const std::array indexes = {std::array{0, 0, 1}, std::array{1001, 0, 1}, std::array{1, -1, 1},
            std::array{1, 2, 1}, std::array{1, 0, -1}, std::array{1, 0, 2}};
        for (const auto &ids : indexes) {
            engine->_localEventMap = syntheticQuestionProgram(ids[0], ids[1], ids[2]);
            engine->_persistentVariables.mapVars[0] = 0;
            const bool gamePaused = gameTimer->isPaused();
            const bool animPaused = animTimer->isPaused();
            game.runGameRoutine([&] { EXPECT_THROW(runEvent(EvtContext(EVT_SOURCE_MAP, 500)), Exception); });
            EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
            EXPECT_EQ(current_screen_type, SCREEN_GAME);
            EXPECT_EQ(gameTimer->isPaused(), gamePaused);
            EXPECT_EQ(animTimer->isPaused(), animPaused);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        }
    });
}

GAME_TEST(MM8Questions, NestedQuestionCannotReplacePendingInputOrContinuations) {
    withQuestionFixture(game, [&] {
        openSyntheticQuestion(game);
        const auto *pending = pGUIWindow_BranchlessDialogue.get();
        typeQuestionText(game, "al");
        game.runGameRoutine([&] { runEvent(EvtContext(EVT_SOURCE_MAP, 500)); });
        EXPECT_EQ(pGUIWindow_BranchlessDialogue.get(), pending);
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), "al");
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        typeQuestionText(game, "pha");
        submitQuestion(game);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 22);
    });
}

static void replaceQuestionResources() {
    const auto &view = engine->_mm8SessionResources->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = view.additionalNpcDomains;
    inputs.forkContext = view.forkContext;
    inputs.customRecruits = view.customRecruits;
    inputs.classForms = view.classForms;
    auto replacement = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    engine->_mm8SessionResources = std::move(replacement);
}

GAME_TEST(MM8Questions, ReplacedProviderOrMapRefusesPendingNonNpcEffects) {
    withQuestionFixture(game, [&] {
        openSyntheticQuestion(game);
        typeQuestionText(game, "alpha");
        const auto generation = engine->_mm8SessionResources->generation();
        game.runGameRoutine([&] { replaceQuestionResources(); });
        EXPECT_GT(engine->_mm8SessionResources->generation(), generation);
        EXPECT_FALSE(pGUIWindow_BranchlessDialogue->isCurrentMM8Question());
        submitQuestion(game);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        openSyntheticQuestion(game);
        const MapId map = engine->_currentLoadedMapId;
        game.runGameRoutine([&] {
            // A source-boundary fixture, restored before the next world frame. Actual resumed travel is separate.
            engine->_currentLoadedMapId = pMapTable->GetMapInfo("out02.odm");
            EXPECT_FALSE(pGUIWindow_BranchlessDialogue->isCurrentMM8Question());
            releaseBranchlessDialogue();
            engine->_currentLoadedMapId = map;
        });
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
    });
}

static EvtProgram chainedQuestionProgram(int mode, int npcId = 0) {
    EvtProgram result;
    auto add = [&](EvtInstruction instruction, int step) {
        instruction.gameTitle = GameTitle::MM8;
        instruction.step = step;
        result.add(500, std::move(instruction));
    };
    EvtInstruction question(EVENT_InputString);
    question.data.question_descr = {1, 0, 1};
    question.target_step = 4;
    add(question, 0);
    EvtInstruction marker(EVENT_Set);
    marker.data.variable_descr = {VAR_MapPersistentVariable_0, 11};
    add(marker, 1);
    EvtInstruction reply(EVENT_ShowMessage);
    reply.data.text_id = 2;
    add(reply, 2);
    add(EvtInstruction(EVENT_Exit), 3);
    if (mode) {
        if (mode == 3) {
            EvtInstruction nextNpc(EVENT_SpeakNPC);
            nextNpc.data.npc_descr.npc_id = npcId;
            add(nextNpc, 4);
            add(EvtInstruction(EVENT_Exit), 5);
            return result;
        }
        EvtInstruction travel(EVENT_MoveToMap);
        travel.data.move_map_descr = {0, 0, 0, 0, 0, 0, HOUSE_INVALID, mode == 1 ? 8 : 0};
        travel.str = mode == 1 ? "0" : "out02.odm";
        add(travel, 4);
        marker.data.variable_descr.value = 99;
        add(marker, 5);
        add(EvtInstruction(EVENT_Exit), 6);
    } else {
        add(EvtInstruction(EVENT_PressAnyKey), 4);
        question.target_step = 8;
        add(question, 5);
        marker.data.variable_descr.value = 33;
        add(marker, 6);
        add(EvtInstruction(EVENT_Exit), 7);
        marker.data.variable_descr.value = 44;
        add(marker, 8);
        add(reply, 9);
        add(EvtInstruction(EVENT_Exit), 10);
    }
    return result;
}

template<class Check>
static void withQuestionNpcFixture(EngineController &game, int mode, Check check, int topicSlot = 0) {
    withQuestionFixture(game, [&] {
        auto actor = std::ranges::find_if(pActors, [](Actor &candidate) {
            return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.CanAct() && candidate.ActorFriend() &&
                candidate.GetActorsRelation(nullptr) == HOSTILITY_FRIENDLY &&
                candidate.npcId > 0 && std::cmp_less(candidate.npcId, pNPCStats->pNPCData.size());
        });
        ASSERT_NE(actor, pActors.end());
        auto &npc = pNPCStats->pNPCData[actor->npcId];
        const auto originalNpc = npc;
        const auto originalTopic = pNPCTopics[500];
        const auto originalReply = pNPCTopics[1].pText;
        ScopeGuard restore([&] {
            npc = originalNpc;
            pNPCTopics[500] = originalTopic;
            pNPCTopics[1].pText = originalReply;
        });
        // Synthetic topic on an existing authored native street NPC; no actor/NPC identity or surface is replaced.
        npc.canJoin = false;
        npc.dialogue_1_evt_id = npc.dialogue_2_evt_id = npc.dialogue_3_evt_id = npc.dialogue_4_evt_id = npc.dialogue_5_evt_id = npc.dialogue_6_evt_id = 0;
        if (topicSlot == 0)
            npc.dialogue_1_evt_id = 500;
        else
            npc.dialogue_6_evt_id = 500;
        pNPCTopics[500].pTopic = "Question continuation fixture";
        pNPCTopics[1].pText = "Owned continuation reply";
        engine->_globalEventMap = chainedQuestionProgram(mode, actor->npcId);
        game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
        game.pointMouseAtActor(actor->id);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_EQ(speakingNpcId, actor->npcId);
        engine->_persistentVariables.mapVars[0] = 0;
        game.pressGuiButton("NpcDialogue_Option0");
        game.tick();
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        ASSERT_NE(pGUIWindow_BranchlessDialogue->mm8Question(), nullptr);
        check(npc);
        game.goToGame();
        if (pDialogueWindow)
            game.runGameRoutine([] { DialogueEnding(); current_screen_type = SCREEN_GAME; });
    });
}

GAME_TEST(MM8Questions, OwnedNpcQuestionPressAnyKeyQuestionChainReturnsItsReplyOnce) {
    withQuestionNpcFixture(game, false, [&](NPCData &) {
        typeQuestionText(game, "alpha");
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue->opcode(), EVENT_PressAnyKey);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue->mm8Question(), nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        ASSERT_NE(pGUIWindow_BranchlessDialogue->mm8Question(), nullptr);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        typeQuestionText(game, "beta");
        auto replyTape = tapes.drawnTexts();
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        test.stopTaping();
        EXPECT_CONTAINS(replyTape.flatten().map([](const DrawnText &text) { return text.text; }), "Owned continuation reply");
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 44);
        EXPECT_EQ(current_npc_text, "Owned continuation reply");
        ASSERT_NE(pDialogueWindow, nullptr);
        auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        ASSERT_NE(dialogue, nullptr);
        EXPECT_EQ(dialogue->displayedDialogueType(), DIALOGUE_SCRIPTED_LINE_1);
        game.tick(2);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 44);
    });
}

GAME_TEST(MM8Questions, ResumedEntryExitModalIsNotReplacedByOldNpcReturn) {
    withQuestionNpcFixture(game, true, [&](NPCData &) {
        typeQuestionText(game, "alpha");
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        ASSERT_NE(pDialogueWindow, nullptr);
        EXPECT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
        EXPECT_NE(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        game.pressGuiButton("Transition_No");
        game.tick();
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
    });
}

GAME_TEST(MM8Questions, StaleNpcQuestionTeardownCannotApplyEitherContinuation) {
    withQuestionNpcFixture(game, false, [&](NPCData &npc) {
        typeQuestionText(game, "alpha");
        npc.dialogue_1_evt_id = 501;
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(pDialogueWindow, nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
    });
}

GAME_TEST(MM8Questions, BothCopiedNpcAlternativesAreRetiredAfterChoosingOne) {
    withQuestionNpcFixture(game, 0, [&](NPCData &) {
        const auto copied = *pGUIWindow_BranchlessDialogue->mm8Question();
        typeQuestionText(game, "wrong");
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 11);
        game.runGameRoutine([&] {
            EXPECT_THROW(startMM8QuestionDialogue(copied), Exception);
            EXPECT_THROW(GUIWindow_BranchlessDialogue(EVENT_PressAnyKey, copied.incorrect), Exception);
            EXPECT_THROW(GUIWindow_BranchlessDialogue(EVENT_PressAnyKey, copied.success), Exception);
        });
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 11);
    });
}

GAME_TEST(MM8Questions, ClosingOlderQuestionDoesNotRestoreOverNewerScreen) {
    withQuestionNpcFixture(game, 0, [&](NPCData &) {
        const auto *dialogue = pDialogueWindow.get();
        current_screen_type = SCREEN_MENU; // Explicit replacement-screen fixture; not a native menu-input claim.
        game.runGameRoutine([&] { releaseBranchlessDialogue(); });
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(pDialogueWindow.get(), dialogue);
        EXPECT_EQ(current_screen_type, SCREEN_MENU);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        current_screen_type = SCREEN_NPC_DIALOGUE;
    });
}

GAME_TEST(MM8Questions, ResumedMapTravelDoesNotRestoreOriginalConversation) {
    withQuestionNpcFixture(game, 2, [&](NPCData &) {
        const auto original = engine->_currentLoadedMapId;
        typeQuestionText(game, "alpha");
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        const auto target = pMapTable->GetMapInfo("out02.odm");
        if (engine->_currentLoadedMapId != target || pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        game.tick(2);
        EXPECT_NE(engine->_currentLoadedMapId, original);
        EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(pDialogueWindow, nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
    });
}

GAME_TEST(MM8Questions, ResumedNewNpcConversationKeepsItsNewWindowInsteadOfOldReplyRefresh) {
    withQuestionNpcFixture(game, 3, [&](NPCData &) {
        typeQuestionText(game, "alpha");
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        ASSERT_NE(pDialogueWindow, nullptr);
        auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        ASSERT_NE(dialogue, nullptr);
        // A replacement conversation on the same NPC has its own epoch, surface, initial dialogue and context.
        // The older question may neither restore its reply over that window nor tear down the new owner's UI.
        EXPECT_EQ(dialogue->displayedDialogueType(), DIALOGUE_MAIN);
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_GT(speakingNpcId, 0);
        ASSERT_EQ(houseNpcs.size(), 1u);
        EXPECT_EQ(houseNpcs[0].npc, &pNPCStats->pNPCData[speakingNpcId]);
        EXPECT_NE(houseNpcs[0].icon, nullptr);
        const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[speakingNpcId], 0);
        ASSERT_TRUE(context);
        EXPECT_TRUE(isCurrentMM8NpcTopicContext(*context));
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_TRUE(isCurrentMM8NpcTopicContext(*context));
    });
}

GAME_TEST(MM8Questions, SixthNativeTopicRestoresAndDrawsItsOwnIncorrectReply) {
    withQuestionNpcFixture(game, 0, [&](NPCData &) {
        // The failed branch is deliberately given a synthetic reply; a sixth-column question must display that
        // reply through the same guarded NPC return as columns1..5, without falling back to the NPC greeting.
        typeQuestionText(game, "wrong");
        auto replyTape = tapes.drawnTexts();
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        test.stopTaping();
        EXPECT_CONTAINS(replyTape.flatten().map([](const DrawnText &text) { return text.text; }), "Owned continuation reply");
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        ASSERT_NE(dialogue, nullptr);
        EXPECT_EQ(dialogue->displayedDialogueType(), DIALOGUE_SCRIPTED_LINE_6);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 11);
    }, 5);
}

GAME_TEST(MM8Questions, PendingNpcQuestionOwnsBodyWithoutErasingItsUnderlyingReply) {
    withQuestionNpcFixture(game, 0, [&](NPCData &npc) {
        ASSERT_TRUE(pGUIWindow_BranchlessDialogue->ownsMM8NpcBody(npc));
        const NPCData detached = npc;
        EXPECT_FALSE(pGUIWindow_BranchlessDialogue->ownsMM8NpcBody(detached));
        current_npc_text = "Underlying NPC reply"; // Explicit body-state fixture on the actual retained NPC window.
        auto textTape = tapes.drawnTexts();
        test.startTaping();
        game.tick(2);
        test.stopTaping();
        const auto texts = textTape.flatten().map([](const DrawnText &text) { return text.text; });
        EXPECT_CONTAINS(texts, "Owned question?");
        EXPECT_MISSES(texts, "Underlying NPC reply");
        EXPECT_EQ(current_npc_text, "Underlying NPC reply"); // Presentation must not erase authored dialogue state.
        typeQuestionText(game, "wro");
        const auto *pending = pGUIWindow_BranchlessDialogue.get();
        const auto flags = npc.flags;
        auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        ASSERT_NE(dialogue, nullptr);
        const auto topic = dialogue->displayedDialogueType();
        game.pressGuiButton("NpcDialogue_Option0");
        game.tick();
        EXPECT_EQ(pGUIWindow_BranchlessDialogue.get(), pending);
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), "wro");
        EXPECT_EQ(current_npc_text, "Underlying NPC reply");
        EXPECT_EQ(npc.flags, flags);
        EXPECT_EQ(dialogue->displayedDialogueType(), topic);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        typeQuestionText(game, "ng");
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        test.stopTaping();
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        EXPECT_CONTAINS(textTape.flatten().map([](const DrawnText &text) { return text.text; }), "Owned continuation reply");
    });
}
