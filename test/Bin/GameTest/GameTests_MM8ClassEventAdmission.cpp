#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ScopedPromotionTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtContinuation.h"
#include "Engine/Evt/Processor.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UITransition.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace {
constexpr int guardEvent = 500;

EvtInstruction guardVariable(EvtOpcode opcode, EvtVariable variable, int value) {
    EvtInstruction result(opcode);
    result.data.variable_descr = {variable, value};
    return result;
}

EvtProgram guardProgram(std::vector<EvtInstruction> instructions) {
    EvtProgram result;
    for (size_t step = 0; step < instructions.size(); ++step) {
        instructions[step].gameTitle = GameTitle::MM8;
        instructions[step].step = step;
        result.add(guardEvent, instructions[step]);
    }
    return result;
}

EvtInstruction guardPartySelector() {
    EvtInstruction result(EVENT_ForPartyMember);
    result.who = CHOOSE_PARTY;
    return result;
}

EvtProgram guardRewardProgram(bool recruit = false) {
    std::vector instructions = {guardPartySelector(), guardVariable(EVENT_Add, VAR_Experience, 111)};
    if (recruit)
        instructions.push_back(guardVariable(EVENT_Add, VAR_MM8_Players, 49));
    instructions.push_back(guardVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION)));
    instructions.push_back(EvtInstruction(EVENT_Exit));
    return guardProgram(std::move(instructions));
}

class ClassEventFixture {
 public:
    explicit ClassEventFixture(EngineController &game) : _game(game),
        _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _noDamage(engine->config->debug.NoDamage.value()) {
        createNativePromotionHero(game);
        _global = engine->_globalEventMap;
        _npc = pNPCStats->pNPCData[promotionNpc];
        _topic = pNPCTopics[guardEvent];
        auto replacement = scopedPromotionProvider();
        _previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = std::move(replacement);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true);
        _game.runGameRoutine([] {
            initializePromotionSubjects(std::array<size_t, 1>{7});
            pParty->pCharacters[0].classType = CLASS_MM8_KNIGHT;
        });
    }
    ~ClassEventFixture() {
        _game.goToGame();
        engine->_globalEventMap = std::move(_global);
        if (_localModified)
            engine->_localEventMap = std::move(_local);
        pNPCStats->pNPCData[promotionNpc] = _npc;
        pNPCTopics[guardEvent] = _topic;
        _game.goToMainMenu();
        for (auto &character : pParty->pCharacters.roster())
            character.mm8ClassForm.reset();
        engine->_mm8SessionResources = std::move(_previous);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
        engine->config->debug.NoDamage.setValue(_noDamage);
    }

    void installGlobal(EvtProgram program) {
        engine->_globalEventMap = std::move(program);
        pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id = guardEvent;
        pNPCTopics[guardEvent].pTopic = "Synthetic class-event guard";
    }

    void installLocal(EvtProgram program) {
        if (!_localModified)
            _local = engine->_localEventMap;
        _localModified = true;
        engine->_localEventMap = std::move(program);
    }

    void openStreet(EvtProgram program) {
        installGlobal(std::move(program));
        _game.runGameRoutine([] { initializeNPCDialogue(promotionNpc, 0); });
        _game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    }

 private:
    EngineController &_game;
    bool _fix;
    bool _noDamage;
    bool _localModified = false;
    EvtProgram _global;
    EvtProgram _local;
    NPCData _npc;
    NPCTopic _topic;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

void chooseGuardStreetTopic(EngineController &game) {
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[promotionNpc], 2);
    ASSERT_TRUE(context);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    std::string id;
    for (const auto *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectNPCDialogueOption &&
            button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_3))
            id = button->id;
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick();
}
} // namespace

GAME_TEST(MM8ClassEventAdmission, ActualHouseInputRefusesBeforeEarlierRewardButNativeControlStillRuns) {
    for (bool registered : {true, false}) {
        SCOPED_TRACE(registered);
        ClassEventFixture fixture(game);
        if (registered)
            pParty->pCharacters[0].mm8ClassForm = scopedBase().form;
        enterAuthoredPromotionHouse(game);
        fixture.installGlobal(guardRewardProgram()); // Explicit synthetic function, not a claimed native quest family.
        window_SpeakInHouse->reinitDialogueWindow();
        window_SpeakInHouse->initializeNPCDialogueButtons(prepareScriptedNPCDialogueTopics(&pNPCStats->pNPCData[promotionNpc]));
        const uint64_t experience = pParty->pCharacters[0].experience;
        GUIWindow *dialogue = pDialogueWindow.get();
        current_npc_text = "Synthetic prior reply";
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        pressPromotionChoice(game, guardEvent); // The real selected HOUSE button builds the private active dispatch.
        const auto &hero = pParty->pCharacters[0];
        EXPECT_EQ(hero.experience, experience + (registered ? 0 : 111));
        EXPECT_EQ(hero.classType, registered ? CLASS_MM8_KNIGHT : CLASS_MM8_CHAMPION);
        EXPECT_EQ(hero.mm8ClassForm, registered ? scopedBase().form : std::nullopt);
        if (registered) {
            EXPECT_EQ(current_npc_text, "Synthetic prior reply");
            EXPECT_EQ(pDialogueWindow.get(), dialogue); // A handled refusal must skip the old NPC UI tail.
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
        }
    }
}

GAME_TEST(MM8ClassEventAdmission, MapInvocationIncludesFutureRecruitAndNonzeroEntryButCompareOnlyKeepsNativeMeaning) {
    ClassEventFixture fixture(game);
    auto &hero = pParty->pCharacters[0];
    auto &inactive = pParty->pCharacters.rosterAt(49);
    inactive.classType = CLASS_MM8_KNIGHT;
    inactive.mm8ClassForm = scopedBase().form;
    fixture.installLocal(guardRewardProgram(true));
    const auto experience = hero.experience;
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto refused = runEventWithResult(EvtContext(EVT_SOURCE_MAP, guardEvent), 1);
    EXPECT_TRUE(refused.scopedPromotionHandled);
    EXPECT_FALSE(refused.postContext);
    EXPECT_EQ(hero.experience, experience);
    EXPECT_EQ(hero.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(pParty->pCharacters.size(), 1u); // No earlier Add Players may publish the inactive registered body.
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);

    hero.mm8ClassForm = scopedBase().form;
    auto compare = guardVariable(EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT));
    compare.target_step = 4;
    fixture.installLocal(guardProgram({guardPartySelector(), compare, guardVariable(EVENT_Add, VAR_Experience, 111),
        EvtInstruction(EVENT_Exit), guardVariable(EVENT_Add, VAR_Experience, 222), EvtInstruction(EVENT_Exit)}));
    const auto allowed = runEventWithResult(EvtContext(EVT_SOURCE_MAP, guardEvent));
    EXPECT_FALSE(allowed.scopedPromotionHandled);
    EXPECT_EQ(hero.experience, experience + 111); // Registered shadow does not satisfy the ordinary native comparison.
    EXPECT_EQ(hero.mm8ClassForm, scopedBase().form);
}

GAME_TEST(MM8ClassEventAdmission, RealNpcPromptLeaseRechecksClassAdmissionBeforeOwnedResume) {
    ClassEventFixture fixture(game);
    fixture.openStreet(guardProgram({EvtInstruction(EVENT_PressAnyKey), guardVariable(EVENT_Add, VAR_Experience, 111),
        guardVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION)), EvtInstruction(EVENT_Exit)}));
    const auto experience = pParty->pCharacters[0].experience;
    chooseGuardStreetTopic(game);
    ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
    const auto continuation = pGUIWindow_BranchlessDialogue->continuation();
    ASSERT_TRUE(continuation);
    ASSERT_TRUE(continuation->context.mm8NpcTopic);
    pParty->pCharacters[0].mm8ClassForm = scopedBase().form; // Explicit same-provider identity race while native lease is pending.
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    EXPECT_EQ(pParty->pCharacters[0].experience, experience);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(pParty->pCharacters[0].mm8ClassForm, scopedBase().form);
    runEvent(continuation->context, continuation->step); // A copied context never acquires resume authority.
    EXPECT_EQ(pParty->pCharacters[0].experience, experience);
}

GAME_TEST(MM8ClassEventAdmission, RealMapEntryConfirmationRefusesBeforePlacementAndLateReward) {
    ClassEventFixture fixture(game);
    EvtInstruction entry(EVENT_MoveToMap);
    entry.str = "0";
    entry.data.move_map_descr = {1234, 4321, 1000, 0, 0, 0, HOUSE_INVALID, 8};
    fixture.installLocal(guardProgram({entry, guardVariable(EVENT_Add, VAR_Experience, 111),
        guardVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION)), EvtInstruction(EVENT_Exit)}));
    runEvent(EvtContext(EVT_SOURCE_MAP, guardEvent)); // Produces the actual pending window and continuation, never a fake lease.
    ASSERT_NE(pDialogueWindow, nullptr);
    ASSERT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
    const auto position = pParty->pos;
    const auto map = engine->_currentLoadedMapId;
    const auto experience = pParty->pCharacters[0].experience;
    pParty->pCharacters[0].mm8ClassForm = scopedBase().form;
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("Transition_Yes");
    game.tick();
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(engine->_currentLoadedMapId, map);
    EXPECT_FALSE(engine->_pendingTransition);
    EXPECT_EQ(pParty->pCharacters[0].experience, experience);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    ASSERT_NE(pDialogueWindow, nullptr);
    EXPECT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
    game.pressGuiButton("Transition_No");
    game.tick();
}
