#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Utility/ScopeGuard.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "OffscreenCaptureForTest.h"

// These tests fixture access to a late-game map and historical prerequisites. They do not acquire campaign access.
// All geometry, NPCs, topics, strings, scripts and resource/class providers remain the actual selected native data.
static constexpr int questionNpc = 26;
static constexpr HouseId questionHouse = static_cast<HouseId>(184);
static constexpr int questionDoorEvent = 201;
static constexpr ItemId questionReward = static_cast<ItemId>(629);
static constexpr std::array<int, 3> questionEvents = {164, 165, 166};
static constexpr std::array<int, 3> questionSolvedBits = {94, 95, 96};
static constexpr std::array<unsigned int, 6> askingTopics = {164, 165, 166, 0, 0, 0};
static constexpr std::array<unsigned int, 6> answeredTopics = {160, 161, 162, 171, 0, 0};

static void createNativeQuestionHero(EngineController &game) {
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
    game.tick(11); // Finish the authored starting-guard arrival before entering a later native conversation.
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
}

static void enterAuthoredQuestionHouse(EngineController &game) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("d35.blv"), Vec3f(3550, 300, 1), 270);
    game.goToGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(questionDoorEvent));
    ASSERT_EQ(engine->_localEventMap.instruction(questionDoorEvent, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(questionDoorEvent, 0).data.house_id, questionHouse);
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == questionHouse;
    };
    for (size_t faceId = 0; faceId < pIndoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pIndoor->faces[faceId];
        if (face.eventId != questionDoorEvent || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            if (!pIndoor->GetSector(stand))
                continue;
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimedPitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aimedPitch, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // A face can be occluded from one side. Try the next bounded real-input approach.
                }
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
            if (entered)
                break;
        }
    }
    ASSERT_TRUE(entered) << "No clickable authored indoor face opened the native question house";
    ASSERT_EQ(pNPCStats->pNPCData[questionNpc].house, questionHouse);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[questionNpc], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[questionNpc]);
    ASSERT_EQ(window_SpeakInHouse->houseId(), questionHouse);
}

static std::array<unsigned int, 6> nativeQuestionTopics() {
    const auto &npc = pNPCStats->pNPCData[questionNpc];
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
        npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static void chooseNativeQuestionTopic(EngineController &game, int event) {
    if (current_screen_type != SCREEN_HOUSE)
        enterAuthoredQuestionHouse(game);
    const auto topics = nativeQuestionTopics();
    const auto found = std::ranges::find(topics, event);
    ASSERT_NE(found, topics.end());
    const int slot = static_cast<int>(found - topics.begin());
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[questionNpc], slot);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, questionNpc);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, std::to_underlying(questionHouse));
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 46);
    EXPECT_EQ(context->eventId, event);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [slot](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot;
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick(2);
}

static void expectRestoredQuestionTopics() {
    EXPECT_EQ(nativeQuestionTopics(), (std::array<unsigned int, 6>{160, 161, 162, 171, 0, 0}));
}

static void prepareNativeQuestionJourney(EngineController &game, bool houseMovies = false) {
    createNativeQuestionHero(game);
    if (houseMovies)
        engine->config->debug.NoVideo.setValue(false); // Only hidden presentation checks opt in after new-game startup.
    game.teleportTo(pMapTable->GetMapInfo("d35.blv"), Vec3f(3550, 300, 1), 270);
    game.goToGame();
    // Explicit late-game prerequisites and supply state. The journey itself must perform every NPC topic mutation.
    for (int bit : {47, 48, 50, 52, 54, 94, 95, 96, 97, 98, 220, 235})
        pParty->_questBits.reset(static_cast<QuestBit>(bit));
    pParty->_questBits.set(static_cast<QuestBit>(46));
    for (int note = 10; note <= 16; ++note)
        pParty->setAutonote(note, false);
    pParty->PartyTimes.HistoryEventTimes[15] = Time();
    currentLocationInfo().reputation = 37;
    pParty->pCharacters[0].inventory.clear();
    (void)pParty->takeHoldingItem();
    pParty->pCharacters[0].setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
    enterAuthoredQuestionHouse(game);
    ASSERT_EQ(nativeQuestionTopics()[0], 159u);
    chooseNativeQuestionTopic(game, 159);
    EXPECT_EQ(nativeQuestionTopics(), (std::array<unsigned int, 6>{160, 161, 162, 163, 0, 0}));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(235)]);
    EXPECT_EQ(pNPCStats->pNPCData[23].dialogue_1_evt_id, 155u);
    EXPECT_EQ(pNPCStats->pNPCData[23].dialogue_2_evt_id, 156u);
    EXPECT_EQ(pNPCStats->pNPCData[23].greetingIndex,
        engine->_globalEventMap.instruction(159, 7).data.npc_descr.greeting);
    for (size_t counter = 29; counter <= 31; ++counter)
        EXPECT_EQ(engine->_persistentVariables.mapVars[counter], 4);
    // Native159 adds a fourth topic. Reopen through ordinary input so the existing menu is rebuilt from those data.
    enterAuthoredQuestionHouse(game);
    chooseNativeQuestionTopic(game, 163);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(98)]);
    EXPECT_EQ(nativeQuestionTopics(), (std::array<unsigned int, 6>{164, 165, 166, 0, 0, 0}));
}

static void openNativeQuestion(EngineController &game, size_t question) {
    if (nativeQuestionTopics()[3] == 171)
        chooseNativeQuestionTopic(game, 171);
    chooseNativeQuestionTopic(game, questionEvents[question]);
    ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    const auto *owned = pGUIWindow_BranchlessDialogue->mm8Question();
    ASSERT_NE(owned, nullptr);
    const auto &instruction = engine->_globalEventMap.instruction(questionEvents[question], 1);
    ASSERT_EQ(instruction.opcode, EVENT_InputString);
    EXPECT_EQ(owned->question, pNPCTopics.at(instruction.data.question_descr.question - 1).pText);
    EXPECT_EQ(owned->answer1, engine->_levelStrings.at(instruction.data.question_descr.answer1));
    EXPECT_EQ(owned->answer2, engine->_levelStrings.at(instruction.data.question_descr.answer2));
    EXPECT_EQ(owned->success.context.eventId, questionEvents[question]);
    EXPECT_EQ(owned->success.step, instruction.target_step);
    EXPECT_EQ(owned->incorrect.step, 2);
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty());
}

static void typeNativeQuestionText(EngineController &game, std::string_view text) {
    for (unsigned char character : text) {
        PlatformKey key;
        PlatformModifiers modifiers = 0;
        if (character == ' ') {
            key = PlatformKey::KEY_SPACE;
        } else {
            const bool upper = character >= 'A' && character <= 'Z';
            const unsigned char lower = upper ? character - 'A' + 'a' : character;
            ASSERT_GE(lower, 'a');
            ASSERT_LE(lower, 'z');
            key = static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_A) + lower - 'a');
            if (upper)
                modifiers = MOD_SHIFT;
        }
        auto press = std::make_unique<PlatformKeyEvent>();
        press->type = EVENT_KEY_PRESS;
        press->window = application->window();
        press->key = key;
        press->mods = modifiers;
        press->isAutoRepeat = false;
        game.postEvent(std::move(press));
        game.releaseKey(key);
        game.tick();
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr); // Ordinary typed characters never act like PressAnyKey.
        EXPECT_EQ(pGUIWindow_BranchlessDialogue->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    }
}

static void submitNativeQuestion(EngineController &game, bool confirm = true) {
    game.pressAndReleaseKey(confirm ? PlatformKey::KEY_RETURN : PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    EXPECT_EQ(window_SpeakInHouse->houseId(), questionHouse);
    expectRestoredQuestionTopics();
}

static int countNativeQuestionRewards() {
    int count = pParty->pPickedItem.itemId == questionReward;
    for (const auto &character : pParty->pCharacters.roster())
        for (const auto item : character.inventory.entries())
            count += item->itemId == questionReward;
    return count;
}

struct NativeQuestionProgress {
    decltype(Party::_questBits) quests = pParty->_questBits;
    decltype(Party::mm8AutonoteBits) notes = pParty->mm8AutonoteBits;
    Time history = pParty->PartyTimes.HistoryEventTimes[15];
    int reputation = currentLocationInfo().reputation;
    int food = pParty->GetFood();
    int gold = pParty->uNumGold;
    int bankGold = pParty->uNumGoldInBank;
    int health = pParty->pCharacters[0].health;
    int mana = pParty->pCharacters[0].mana;
    uint64_t experience = pParty->pCharacters[0].experience;
    int skillPoints = pParty->pCharacters[0].uSkillPoints;
    Class classType = pParty->pCharacters[0].classType;
    int rewards = countNativeQuestionRewards();
};

static void expectNativeQuestionProgress(const NativeQuestionProgress &expected) {
    EXPECT_EQ(pParty->_questBits, expected.quests);
    EXPECT_EQ(pParty->mm8AutonoteBits, expected.notes);
    EXPECT_EQ(pParty->PartyTimes.HistoryEventTimes[15], expected.history);
    EXPECT_EQ(currentLocationInfo().reputation, expected.reputation);
    EXPECT_EQ(pParty->GetFood(), expected.food);
    EXPECT_EQ(pParty->uNumGold, expected.gold);
    EXPECT_EQ(pParty->uNumGoldInBank, expected.bankGold);
    EXPECT_EQ(pParty->pCharacters[0].health, expected.health);
    EXPECT_EQ(pParty->pCharacters[0].mana, expected.mana);
    EXPECT_EQ(pParty->pCharacters[0].experience, expected.experience);
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, expected.skillPoints);
    EXPECT_EQ(pParty->pCharacters[0].classType, expected.classType);
    EXPECT_EQ(countNativeQuestionRewards(), expected.rewards);
}

static std::string nativeQuestionReply(size_t question, int step) {
    return pNPCTopics.at(engine->_globalEventMap.instruction(questionEvents[question], step).data.text_id - 1).pText;
}

static void expectNativeQuestionReply(size_t question, int step) {
    const auto &instruction = engine->_globalEventMap.instruction(questionEvents[question], step);
    ASSERT_EQ(instruction.opcode, EVENT_ShowMessage);
    EXPECT_EQ(current_npc_text, pNPCTopics.at(instruction.data.text_id - 1).pText);
}

static std::string nativeAnswer(size_t question, bool alternative) {
    const auto &instruction = engine->_globalEventMap.instruction(questionEvents[question], 1);
    return engine->_levelStrings.at(alternative ? instruction.data.question_descr.answer2 : instruction.data.question_descr.answer1);
}

static void addNativeSolvedProgress(NativeQuestionProgress *expected, size_t question, const std::array<bool, 3> &before) {
    const int totalBefore = std::ranges::count(before, true);
    if (totalBefore == 2) {
        // The authored final path jumps past its own solved-bit write. Completion97, not all94..96, owns the reward.
        for (int bit : {97, 48, 50, 52, 54, 47, 220})
            expected->quests.set(static_cast<QuestBit>(bit));
        expected->quests.reset(static_cast<QuestBit>(46));
        for (int note : {11, 12, 15})
            expected->notes.reset(note);
        expected->notes.set(13);
        if (!expected->history)
            expected->history = pParty->GetPlayingTime();
        ++expected->rewards;
    } else {
        expected->quests.set(static_cast<QuestBit>(questionSolvedBits[question]));
        auto solved = before;
        solved[question] = true;
        for (int note = 10; note <= 16; ++note)
            expected->notes.reset(note);
        if (totalBefore == 0) {
            constexpr std::array<int, 3> singleNotes = {10, 14, 16};
            expected->notes.set(singleNotes[question]);
        } else {
            expected->notes.set(solved[0] && solved[1] ? 11 : solved[0] && solved[2] ? 12 : 15);
        }
    }
}

GAME_TEST(MM8NativeQuestions, AllThreeAuthoredQuestionsAcceptBothMapBankAlternativesAndAsciiCase) {
    for (size_t question = 0; question < questionEvents.size(); ++question) {
        for (bool alternative : {false, true}) {
            SCOPED_TRACE(fmt::format("question={} alternative={}", question, alternative));
            prepareNativeQuestionJourney(game);
            NativeQuestionProgress expected;
            openNativeQuestion(game, question);
            expectNativeQuestionProgress(expected);
            std::string answer = nativeAnswer(question, alternative);
            ASSERT_FALSE(answer.empty());
            ASSERT_LE(answer.size(), 15u);
            if (alternative)
                for (char &letter : answer)
                    if (letter >= 'a' && letter <= 'z')
                        letter = letter - 'a' + 'A';
            typeNativeQuestionText(game, answer);
            EXPECT_EQ(keyboardInputHandler->GetTextInput(), answer);
            expectNativeQuestionProgress(expected);
            submitNativeQuestion(game);
            addNativeSolvedProgress(&expected, question, {});
            expectNativeQuestionReply(question, 7);
            expectNativeQuestionProgress(expected);
            chooseNativeQuestionTopic(game, 171);
            chooseNativeQuestionTopic(game, questionEvents[question]);
            EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
            expectNativeQuestionReply(question, 20);
            expectRestoredQuestionTopics();
            expectNativeQuestionProgress(expected); // A solved-topic hint neither reopens input nor repeats its note/reward.
        }
    }
}

GAME_TEST(MM8NativeQuestions, IncorrectBlankWhitespaceAndEscapeExecuteOnlyTheAuthoredIncorrectBranch) {
    for (size_t question = 0; question < questionEvents.size(); ++question) {
        prepareNativeQuestionJourney(game);
        const NativeQuestionProgress expected;
        const std::string answer = nativeAnswer(question, false);
        ASSERT_LT(answer.size(), 14u);
        const std::array<std::string, 5> submissions = {std::string(15, 'x'), "", " " + answer, answer + " ", answer};
        for (size_t variant = 0; variant < submissions.size(); ++variant) {
            SCOPED_TRACE(fmt::format("question={} variant={}", question, variant));
            openNativeQuestion(game, question);
            typeNativeQuestionText(game, submissions[variant]);
            EXPECT_EQ(keyboardInputHandler->GetTextInput(), submissions[variant]);
            expectNativeQuestionProgress(expected);
            submitNativeQuestion(game, variant != 4); // Escape after the exact correct word must still be incorrect.
            expectNativeQuestionReply(question, 2);
            expectNativeQuestionProgress(expected);
        }
    }
}

GAME_TEST(MM8NativeQuestions, WrongAnswerThenRightAnswerInOneVisitSolvesTheQuestionOnce) {
    // A wrong answer leaves the question unsolved, and asking it again in the same visit takes the right answer and
    // solves it once.
    prepareNativeQuestionJourney(game);
    const std::string incorrect = nativeQuestionReply(0, 2);
    const std::string solved = nativeQuestionReply(0, 7);

    auto pendingTape = tapes.custom([] { return pGUIWindow_BranchlessDialogue != nullptr; });
    auto replyTape = tapes.custom([&] { return current_npc_text == incorrect ? 2 : current_npc_text == solved ? 7 : 0; });
    auto solvedTape = tapes.questBit(static_cast<QuestBit>(questionSolvedBits[0]));
    auto noteTape = tapes.custom([] { return pParty->hasAutonote(10); });
    auto topicsTape = tapes.custom(&nativeQuestionTopics);
    auto rewardsTape = tapes.custom(&countNativeQuestionRewards);
    test.startTaping();
    game.tick(); // The house conversation, before the question is asked.
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, "wrong");
    submitNativeQuestion(game);
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, nativeAnswer(0, false));
    submitNativeQuestion(game);
    test.stopTaping();

    EXPECT_EQ(pendingTape, tape(false, true, false, true, false));
    EXPECT_EQ(replyTape, tape(0, 2, 0, 7)); // Topic 171 has its own reply before the question is asked again.
    EXPECT_EQ(solvedTape, tape(false, true));
    EXPECT_EQ(noteTape, tape(false, true));
    EXPECT_EQ(topicsTape, tape(askingTopics, answeredTopics, askingTopics, answeredTopics));
    EXPECT_EQ(rewardsTape, tape(0));
}

GAME_TEST(MM8NativeQuestions, FifteenthCharacterLimitAndBackspaceUseTheLiveKeyboardOwner) {
    prepareNativeQuestionJourney(game);
    NativeQuestionProgress expected;
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, std::string(16, 'x'));
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), std::string(15, 'x'));
    expectNativeQuestionProgress(expected);
    for (int erase = 0; erase < 15; ++erase) {
        game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
        game.tick();
    }
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty());
    const std::string answer = nativeAnswer(0, false);
    typeNativeQuestionText(game, answer + "x");
    game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
    game.tick();
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), answer);
    submitNativeQuestion(game);
    addNativeSolvedProgress(&expected, 0, {});
    expectNativeQuestionReply(0, 7);
    expectNativeQuestionProgress(expected);
}

GAME_TEST(MM8NativeQuestions, NativeQuestionBodyAndTypedRowRemainSeparateDuringRealInput) {
    prepareNativeQuestionJourney(game);
    openNativeQuestion(game, 0);
    const std::string prompt = pGUIWindow_BranchlessDialogue->mm8Question()->question;
    const std::string typed = nativeAnswer(0, false).substr(0, 2);
    ASSERT_EQ(typed.size(), 2u);
    auto drawn = tapes.drawnTexts();
    test.startTaping();
    typeNativeQuestionText(game, typed);
    game.tick();
    const auto texts = drawn.flatten();
    const int inputRow = mm8HudViewport.y + mm8HudViewport.h + 1;
    EXPECT_CONTAINS(texts, (DrawnText{typed, colorTable.White, {13, inputRow}}));
    // Wrapping may insert or replace whitespace. Compare the complete body text independently of that layout.
    const auto withoutWrap = [](std::string value) {
        std::erase_if(value, [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; });
        return value;
    };
    EXPECT_TRUE(std::ranges::any_of(texts, [&](const DrawnText &text) {
        return text.position.x == 12 && text.position.y < inputRow && withoutWrap(text.text) == withoutWrap(prompt);
    }));
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), typed);
    EXPECT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    submitNativeQuestion(game, false);
    expectNativeQuestionReply(0, 2);
}

GAME_TEST(MM8NativeQuestions, RightClickExitDoesNotSubmitATypedQuestion) {
    // The right-click exit shortcut leaves a typed question open with its answer intact.
    ASSERT_NO_FATAL_FAILURE(prepareNativeQuestionJourney(game));
    ASSERT_NO_FATAL_FAILURE(openNativeQuestion(game, 0));
    auto &option = engine->config->gameplay.ExitDialogsWithRightButton;
    const bool previous = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous));
    option.setValue(true);
    const std::string answer = nativeAnswer(0, false);
    auto screen = tapes.screen();
    auto text = tapes.custom([] { return std::string(keyboardInputHandler->GetTextInput()); });
    auto solved = tapes.questBit(static_cast<QuestBit>(questionSolvedBits[0]));
    test.startTaping();
    game.tick();
    typeNativeQuestionText(game, answer);
    ASSERT_EQ(text.back(), answer);
    game.pressAndReleaseButton(BUTTON_RIGHT, {100, 100});
    game.tick();
    ASSERT_EQ(screen.back(), SCREEN_BRANCHLESS_NPC_DIALOG);
    EXPECT_EQ(text.back(), answer);
    ASSERT_NO_FATAL_FAILURE(submitNativeQuestion(game));
    test.stopTaping();
    EXPECT_EQ(screen, tape(SCREEN_BRANCHLESS_NPC_DIALOG, SCREEN_HOUSE));
    EXPECT_EQ(solved, tape(false, true));
    expectNativeQuestionReply(0, 7);
}

GAME_TEST(MM8NativeQuestions, PendingHouseQuestionIgnoresLiveUnderlayTopicAndHidesItsOldReply) {
    auto drawn = tapes.drawnTexts();
    for (bool confirm : {true, false}) {
        SCOPED_TRACE(fmt::format("confirm={}", confirm));
        prepareNativeQuestionJourney(game);
        NativeQuestionProgress expected;
        const std::string oldReply = current_npc_text;
        ASSERT_FALSE(oldReply.empty());
        openNativeQuestion(game, 0);
        auto *pending = pGUIWindow_BranchlessDialogue.get();
        const auto *question = pending->mm8Question();
        ASSERT_NE(question, nullptr);
        const std::string prompt = question->question;
        const std::string answer = nativeAnswer(0, false);
        ASSERT_GE(answer.size(), 2u);
        const std::string typed = answer.substr(0, 2);
        auto &npc = pNPCStats->pNPCData[questionNpc];
        ASSERT_TRUE(pending->ownsMM8NpcBody(npc));
        ASSERT_NE(pDialogueWindow, nullptr);
        ASSERT_NE(window_SpeakInHouse, nullptr);
        auto *dialogue = pDialogueWindow.get();
        auto *house = window_SpeakInHouse.get();
        const auto topics = nativeQuestionTopics();
        const auto flags = npc.flags;
        const auto houseDialogue = house->currentDialogue();
        const int houseNpc = currentHouseNpc;
        const auto button = std::ranges::find_if(dialogue->vButtons, [](const GUIButton *candidate) {
            return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
                candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_2);
        });
        ASSERT_NE(button, dialogue->vButtons.end());
        ASSERT_EQ(topics[1], static_cast<unsigned int>(questionEvents[1]));
        const std::string buttonId = (*button)->id;
        // Opening a topic normally clears the old reply. Retain the actual preceding authored reply as a body-state
        // fixture: modal presentation must hide it without erasing it, and a live underlay click must not replace it.
        current_npc_text = oldReply;
        test.startTaping();
        typeNativeQuestionText(game, typed);
        game.pressGuiButton(buttonId);
        game.tick(2);
        test.stopTaping();
        ASSERT_EQ(pGUIWindow_BranchlessDialogue.get(), pending);
        EXPECT_EQ(pending->mm8Question(), question);
        EXPECT_TRUE(pending->ownsMM8NpcBody(npc));
        EXPECT_EQ(pending->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
        EXPECT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), typed);
        EXPECT_EQ(current_npc_text, oldReply);
        EXPECT_EQ(nativeQuestionTopics(), topics);
        EXPECT_EQ(npc.flags, flags);
        ASSERT_EQ(pDialogueWindow.get(), dialogue);
        ASSERT_EQ(window_SpeakInHouse.get(), house);
        EXPECT_EQ(house->currentDialogue(), houseDialogue);
        EXPECT_EQ(currentHouseNpc, houseNpc);
        expectNativeQuestionProgress(expected);
        const auto withoutWrap = [](std::string value) {
            std::erase_if(value, [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; });
            return value;
        };
        const std::string normalizedPrompt = withoutWrap(prompt);
        const std::string normalizedReply = withoutWrap(oldReply);
        ASSERT_FALSE(normalizedReply.empty());
        ASSERT_NE(normalizedPrompt, normalizedReply);
        const auto texts = drawn.flatten();
        EXPECT_TRUE(std::ranges::any_of(texts, [&](const DrawnText &text) {
            return text.position.x == 12 && withoutWrap(text.text) == normalizedPrompt;
        }));
        EXPECT_FALSE(std::ranges::any_of(texts, [&](const DrawnText &text) {
            return withoutWrap(text.text) == normalizedReply;
        }));
        typeNativeQuestionText(game, answer.substr(typed.size()));
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), answer);
        submitNativeQuestion(game, confirm);
        if (confirm)
            addNativeSolvedProgress(&expected, 0, {});
        expectNativeQuestionReply(0, confirm ? 7 : 2);
        expectNativeQuestionProgress(expected);
    }
}

static void replaceSelectedNativeQuestionResources() {
    const auto &view = engine->_mm8SessionResources->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = view.additionalNpcDomains;
    inputs.forkContext = view.forkContext;
    inputs.customRecruits = view.customRecruits;
    inputs.classForms = view.classForms;
    // Deep-copy the current selected native meanings before retiring their original owner. No invented provider.
    auto replacement = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    EXPECT_NE(replacement->generation(), engine->_mm8SessionResources->generation());
    engine->_mm8SessionResources = std::move(replacement);
}

GAME_TEST(MM8NativeQuestions, StaleSelectedProviderRefusesTheAnswerAndRetiresItsRealHouseAndDialogue) {
    prepareNativeQuestionJourney(game);
    const NativeQuestionProgress expected;
    openNativeQuestion(game, 0);
    const std::string answer = nativeAnswer(0, false);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_NE(pDialogueWindow, nullptr);
    replaceSelectedNativeQuestionResources();
    EXPECT_FALSE(pGUIWindow_BranchlessDialogue->isCurrentMM8Question());
    typeNativeQuestionText(game, answer);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    EXPECT_EQ(window_SpeakInHouse, nullptr);
    EXPECT_EQ(pDialogueWindow, nullptr);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    expectNativeQuestionProgress(expected);
    EXPECT_EQ(nativeQuestionTopics(), (std::array<unsigned int, 6>{164, 165, 166, 0, 0, 0})); // No incorrect branch either.
    game.tick(2); // A retained HOUSE would update with a null dialogue window here.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(window_SpeakInHouse, nullptr);
    EXPECT_EQ(pDialogueWindow, nullptr);
    expectNativeQuestionProgress(expected);
}

GAME_TEST(MM8NativeQuestions, EveryCompletionOrderKeepsTheAuthoredLastBitHistoryNotesAndSingleReward) {
    std::array<size_t, 3> order = {0, 1, 2};
    do {
        SCOPED_TRACE(fmt::format("order={}{}{}", order[0], order[1], order[2]));
        prepareNativeQuestionJourney(game);
        NativeQuestionProgress expected;
        std::array<bool, 3> solved{};
        for (size_t question : order) {
            openNativeQuestion(game, question);
            expectNativeQuestionProgress(expected);
            typeNativeQuestionText(game, nativeAnswer(question, false));
            submitNativeQuestion(game);
            addNativeSolvedProgress(&expected, question, solved);
            expectNativeQuestionReply(question, std::ranges::count(solved, true) == 2 ? 22 : 7);
            expectNativeQuestionProgress(expected);
            solved[question] = true;
        }
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(questionSolvedBits[order.back()])]);
        EXPECT_EQ(pParty->pPickedItem.itemId, questionReward);
        ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
        const auto &historyInstruction = engine->_globalEventMap.instruction(questionEvents.back(), 32);
        EXPECT_EQ(historyInstruction.data.variable_descr.type,
            static_cast<EvtVariable>(std::to_underlying(VAR_History_0) + 15));
        EXPECT_EQ(historyInstruction.data.variable_descr.value, 0); // Native history event, not reputation assignment.
        for (int repeat = 0; repeat < 2; ++repeat) {
            chooseNativeQuestionTopic(game, 171);
            ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
            const auto &reply = engine->_globalEventMap.instruction(171, 7);
            EXPECT_EQ(current_npc_text, pNPCTopics.at(reply.data.text_id - 1).pText);
            expectRestoredQuestionTopics();
            expectNativeQuestionProgress(expected);
        }
    } while (std::next_permutation(order.begin(), order.end()));
}

GAME_TEST(MM8NativeQuestions, FullInventoryDoesNotDiscardTheNativeHeldCompletionItem) {
    prepareNativeQuestionJourney(game);
    auto &inventory = pParty->pCharacters[0].inventory;
    while (mm8::addItemById(&inventory, ITEM_REAGENT_WIDOWSWEEP_BERRIES)) {}
    ASSERT_FALSE(inventory.canAdd(mm8::liveInventoryContext().definition(questionReward).footprint));
    const int inventoryCount = inventory.size();
    pParty->PartyTimes.HistoryEventTimes[15] = Time::fromDays(5); // The final Add must preserve an existing timestamp.
    NativeQuestionProgress expected;
    std::array<bool, 3> solved{};
    for (size_t question = 0; question < questionEvents.size(); ++question) {
        openNativeQuestion(game, question);
        typeNativeQuestionText(game, nativeAnswer(question, true));
        submitNativeQuestion(game);
        addNativeSolvedProgress(&expected, question, solved);
        expectNativeQuestionProgress(expected);
        solved[question] = true;
        EXPECT_EQ(inventory.size(), inventoryCount);
    }
    EXPECT_EQ(pParty->pPickedItem.itemId, questionReward);
    EXPECT_EQ(countNativeQuestionRewards(), 1);
    // The authored questions consume no prerequisite item. A full pack still receives their held-cursor reward.
    chooseNativeQuestionTopic(game, 171);
    expectNativeQuestionProgress(expected);
    EXPECT_EQ(inventory.size(), inventoryCount);
}

GAME_TEST(MM8NativeQuestions, FullPacksDropTheHeldItemWhenTheCompletionItemArrives) {
    // With full packs and an item already held, the last correct answer puts the completion item on the cursor and
    // the held item on the ground. The questions are no longer offered afterwards, and their menu topic gives nothing.
    prepareNativeQuestionJourney(game);
    for (Character &body : pParty->pCharacters)
        while (mm8::addItemById(&body.inventory, ITEM_REAGENT_WIDOWSWEEP_BERRIES)) {}
    const size_t last = questionEvents.size() - 1;
    for (size_t question = 0; question < last; ++question) {
        openNativeQuestion(game, question);
        typeNativeQuestionText(game, nativeAnswer(question, true));
        submitNativeQuestion(game);
    }
    openNativeQuestion(game, last);
    typeNativeQuestionText(game, nativeAnswer(last, true));
    Item held;
    mm8::setItemIdIntoNull(&held, static_cast<ItemId>(1));
    game.runGameRoutine([&] { pParty->setHoldingItem(held); });
    auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto rewards = tapes.custom(&countNativeQuestionRewards);
    auto packs = tapes.custom([] {
        int result = 0;
        for (const Character &body : pParty->pCharacters)
            result += body.inventory.size();
        return result;
    });
    auto groundHeld = tapes.custom([&held] {
        return std::ranges::count_if(pSpriteObjects, [&held](const SpriteObject &object) {
            return object.uObjectDescID && object.containing_item.itemId == held.itemId;
        });
    });
    auto topics = tapes.custom(&nativeQuestionTopics);
    test.startTaping();
    game.tick();

    submitNativeQuestion(game);
    chooseNativeQuestionTopic(game, 171);
    test.stopTaping();

    EXPECT_EQ(cursor, tape(held.itemId, questionReward));
    EXPECT_EQ(rewards, tape(0, 1));
    EXPECT_EQ(packs.size(), 1u);
    EXPECT_EQ(groundHeld.adjacentDeltas(), tape(1));
    EXPECT_EQ(topics.back(), (std::array<unsigned int, 6>{160, 161, 162, 171, 0, 0}));
}

GAME_TEST(MM8NativeQuestions, DISABLED_NativePromptTypedRowAndReplyCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *promptPath = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    const char *replyPath = std::getenv("MM8_OFFSCREEN_REPLY_CAPTURE_PATH");
    ASSERT_NE(promptPath, nullptr);
    ASSERT_NE(replyPath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(promptPath));
    ASSERT_TRUE(isOffscreenCapturePath(replyPath));
    ASSERT_NE(std::string_view(promptPath), std::string_view(replyPath));
    prepareNativeQuestionJourney(game, true);
    openNativeQuestion(game, 0);
    ASSERT_NE(pMovie_Track, nullptr); // Capture the real room movie rather than the test harness's black NoVideo surface.
    const std::string answer = nativeAnswer(0, false);
    typeNativeQuestionText(game, answer.substr(0, std::min<size_t>(2, answer.size())));
    writeOffscreenCapture(promptPath, drawOffscreenGameFrame(game, true));
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
    submitNativeQuestion(game, false);
    expectNativeQuestionReply(0, 2);
    writeOffscreenCapture(replyPath, drawOffscreenGameFrame(game, true));
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}

static void finishNativeQuestionProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
        game.tick();
    }
    throw Exception("Native question profile did not settle at ordinary loaded input");
}

static void loadNativeQuestionProfile(EngineController &game, std::string_view name) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishNativeQuestionProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup); // Never silently accept a missing/invalid primary through the old backup.
}

static void saveNativeQuestionProfile(EngineController &game, bool firstSave) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr); // Persist completed replies, never transient input/lease state.
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!firstSave)
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    if (firstSave) {
        game.tick(3);
        game.pressAndReleaseKey(PlatformKey::KEY_Q);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

static void expectNativeQuestionProfileCheckpoint(bool complete) {
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d35.blv"));
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(94)]);
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(95)], complete);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(96)]); // The last native answer takes the direct completion path.
    for (int bit : {47, 48, 50, 52, 54, 97, 220})
        EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(bit)], complete);
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(46)], !complete);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(98)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(235)]);
    for (int note = 10; note <= 16; ++note)
        EXPECT_EQ(pParty->hasAutonote(note), complete ? note == 13 : note == 10);
    EXPECT_EQ(pParty->PartyTimes.HistoryEventTimes[15].isValid(), complete);
    EXPECT_EQ(currentLocationInfo().reputation, 37);
    expectRestoredQuestionTopics();
    EXPECT_EQ(countNativeQuestionRewards(), complete ? 1 : 0);
    if (complete) {
        bool backed = false;
        const auto inspect = [&](const Item &item) {
            if (item.itemId == questionReward) {
                EXPECT_TRUE(item.mm8RawRecord);
                if (item.mm8RawRecord)
                    EXPECT_EQ(item.mm8RawRecord->rawDword(MM8ItemDword::NUMBER), std::to_underlying(questionReward));
                backed |= item.mm8RawRecord.has_value();
            }
        };
        inspect(pParty->pPickedItem);
        for (const auto &character : pParty->pCharacters.roster())
            for (const auto item : character.inventory.entries())
                inspect(*item);
        EXPECT_TRUE(backed);
    }
}

GAME_TEST(MM8NativeQuestions, DISABLED_WriteQuestionProfile) {
    engine->config->debug.NoDamage.setValue(true); // Isolate late-map save continuation from the level-one combat fixture.
    ASSERT_TRUE(mm8::startupSessionProfile());
    prepareNativeQuestionJourney(game);
    saveNativeQuestionProfile(game, true); // Earlier native checkpoint becomes the independently retained .bak.
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, nativeAnswer(0, false));
    submitNativeQuestion(game);
    expectNativeQuestionProfileCheckpoint(false);
    saveNativeQuestionProfile(game, false);
    EXPECT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    expectNativeQuestionProfileCheckpoint(false);
}

GAME_TEST(MM8NativeQuestions, DISABLED_ContinueQuestionProfile) {
    engine->config->debug.NoDamage.setValue(true); // Isolate late-map save continuation from the level-one combat fixture.
    loadNativeQuestionProfile(game, "save000.mm8");
    expectNativeQuestionProfileCheckpoint(false);
    NativeQuestionProgress expected;
    std::array<bool, 3> solved = {true, false, false};
    for (size_t question : {size_t{1}, size_t{2}}) {
        openNativeQuestion(game, question);
        typeNativeQuestionText(game, nativeAnswer(question, true));
        submitNativeQuestion(game);
        addNativeSolvedProgress(&expected, question, solved);
        expectNativeQuestionProgress(expected);
        solved[question] = true;
    }
    expectNativeQuestionProfileCheckpoint(true);
    game.goToGame();
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "quicksave0.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup);
    expectNativeQuestionProfileCheckpoint(true);
}

GAME_TEST(MM8NativeQuestions, DISABLED_VerifyQuestionProfile) {
    engine->config->debug.NoDamage.setValue(true); // Isolate late-map save continuation from the level-one combat fixture.
    loadNativeQuestionProfile(game, "quicksave0.mm8");
    expectNativeQuestionProfileCheckpoint(true);
    const auto history = pParty->PartyTimes.HistoryEventTimes[15];
    enterAuthoredQuestionHouse(game);
    const NativeQuestionProgress expected;
    for (int repeat = 0; repeat < 2; ++repeat) {
        chooseNativeQuestionTopic(game, 171);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        const auto &reply = engine->_globalEventMap.instruction(171, 7);
        EXPECT_EQ(current_npc_text, pNPCTopics.at(reply.data.text_id - 1).pText);
        expectNativeQuestionProgress(expected);
        expectNativeQuestionProfileCheckpoint(true);
        EXPECT_EQ(pParty->PartyTimes.HistoryEventTimes[15], history);
    }
    // Deliberately no save: the private driver verifies both writer primary/backup and this quicksave byte-for-byte.
}

GAME_TEST(MM8NativeQuestions, DISABLED_WriteQuickKeysQuestionProfile) {
    // Quick save does nothing while a question waits for its answer, and quick load drops the waiting question without
    // running either answer. Asked again after the load, the question is solved once.
    engine->config->debug.NoDamage.setValue(true); // Isolate late-map save continuation from the level-one combat fixture.
    ASSERT_TRUE(mm8::startupSessionProfile());
    prepareNativeQuestionJourney(game);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_EQ(getCurrentQuickSave(), "quicksave0.mm8");
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const std::string incorrect = nativeQuestionReply(0, 2);
    const std::string solved = nativeQuestionReply(0, 7);

    auto pendingTape = tapes.custom([] { return pGUIWindow_BranchlessDialogue != nullptr; });
    auto replyTape = tapes.custom([&] { return current_npc_text == incorrect ? 2 : current_npc_text == solved ? 7 : 0; });
    auto solvedTape = tapes.questBit(static_cast<QuestBit>(questionSolvedBits[0]));
    auto topicsTape = tapes.custom(&nativeQuestionTopics);
    auto slotTape = tapes.config(engine->config->gameplay.QuickSavesCount);
    test.startTaping();
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, nativeAnswer(0, false));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishNativeQuestionProfileLoad(game);
    openNativeQuestion(game, 0);
    typeNativeQuestionText(game, nativeAnswer(0, false));
    submitNativeQuestion(game);
    test.stopTaping();

    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave0.mm8");
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_EQ(pendingTape, tape(false, true, false, true, false));
    EXPECT_EQ(replyTape, tape(0, 7));
    EXPECT_EQ(solvedTape, tape(false, true));
    EXPECT_EQ(topicsTape, tape(askingTopics, answeredTopics));
    EXPECT_EQ(slotTape.size(), 1);
    saveNativeQuestionProfile(game, true);
}

GAME_TEST(MM8NativeQuestions, DISABLED_VerifyQuickKeysQuestionProfile) {
    // The quick save taken before the question holds it unsolved, and the save written after the answer holds it
    // solved, so asking again only gives the hint.
    engine->config->debug.NoDamage.setValue(true); // Isolate late-map save continuation from the level-one combat fixture.
    loadNativeQuestionProfile(game, "quicksave0.mm8");
    const std::string hint = nativeQuestionReply(0, 20);

    auto pendingTape = tapes.custom([] { return pGUIWindow_BranchlessDialogue != nullptr; });
    auto hintTape = tapes.custom([&] { return current_npc_text == hint; });
    auto solvedTape = tapes.questBit(static_cast<QuestBit>(questionSolvedBits[0]));
    auto noteTape = tapes.custom([] { return pParty->hasAutonote(10); });
    auto topicsTape = tapes.custom(&nativeQuestionTopics);
    test.startTaping();
    loadNativeQuestionProfile(game, "save000.mm8");
    chooseNativeQuestionTopic(game, 171);
    chooseNativeQuestionTopic(game, questionEvents[0]);
    test.stopTaping();

    EXPECT_EQ(pendingTape, tape(false));
    EXPECT_EQ(hintTape, tape(false, true));
    EXPECT_EQ(solvedTape, tape(false, true));
    EXPECT_EQ(noteTape, tape(false, true));
    EXPECT_EQ(topicsTape, tape(askingTopics, answeredTopics, askingTopics, answeredTopics));
}
