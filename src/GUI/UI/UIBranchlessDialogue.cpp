#include <cassert>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "UIBranchlessDialogue.h"

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Evt/MM6EventRules.h"
#include "Engine/Evt/MM8EvtRules.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Party.h"
#include "Engine/Localization.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Viewport.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIGame.h"

#include "Io/KeyboardInputHandler.h"

#include "Media/MediaPlayer.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

// A value-only synchronous return scope, never an event-dispatch authority. A newly yielded owner must still
// consume its own opaque receipt and pass conversationReturn before it can restore this conversation.
static std::optional<MM8NpcTopicProvenance> mm8QuestionReturnScope;

static bool sameQuestionConversation(const MM8NpcTopicProvenance &left, const MM8NpcTopicProvenance &right) {
    return left.nativeNpcId == right.nativeNpcId && left.surface == right.surface &&
        left.surfaceHouseId == right.surfaceHouseId && left.topicSlot == right.topicSlot &&
        left.loadedMapId == right.loadedMapId && left.resourceGeneration == right.resourceGeneration &&
        left.sessionGeneration == right.sessionGeneration && left.conversationGeneration == right.conversationGeneration;
}

GUIWindow_BranchlessDialogue::GUIWindow_BranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation)
    : GUIWindow(WINDOW_GREETING_NPC, {0, 0}, render->GetRenderDimensions()), _opcode(opcode), _continuation(continuation) {
    if (_continuation && _continuation->context.mm8NpcTopic) {
        _mm8NpcOwner.reset(new MM8NpcTopicContinuationOwner(*_continuation, MM8NpcTopicContinuationOwner::Surface::BRANCHLESS));
        if (!_mm8NpcOwner->valid())
            throw Exception("MM8 NPC prompt has no current pending continuation owner");
    }
    _mm8PreserveConversation = mm8QuestionReturnScope && _continuation && _continuation->context.mm8NpcTopic &&
        sameQuestionConversation(*mm8QuestionReturnScope, *_continuation->context.mm8NpcTopic);
    if (_mm8PreserveConversation) {
        _mm8QuestionPreviousScreen = current_screen_type;
        _mm8PreviousGamePaused = gameTimer->isPaused();
        _mm8PreviousAnimPaused = animTimer->isPaused();
    }
    if (!_continuation)
        captureMM8HouseUnderlay();
    prev_screen_type = current_screen_type;
    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, this);
    current_screen_type = SCREEN_BRANCHLESS_NPC_DIALOG;

    CreateCharacterButtons();
}

GUIWindow_BranchlessDialogue::GUIWindow_BranchlessDialogue(MM8QuestionDialogue question)
    : GUIWindow(WINDOW_GREETING_NPC, {0, 0}, render->GetRenderDimensions()), _opcode(EVENT_InputString),
      _continuation(question.incorrect), _mm8Question(std::move(question)) {
    if (pGUIWindow_BranchlessDialogue || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        engine->_currentLoadedMapId == MAP_INVALID)
        throw Exception("MM8 question requires an unoccupied input owner and selected MM8 session/map resources");
    if (_mm8Question->incorrect.context.mm8NpcTopic || _mm8Question->success.context.mm8NpcTopic) {
        _mm8NpcOwner.reset(new MM8NpcTopicContinuationOwner(_mm8Question->incorrect, MM8NpcTopicContinuationOwner::Surface::BRANCHLESS));
        _mm8SuccessOwner.reset(new MM8NpcTopicContinuationOwner(_mm8Question->success, MM8NpcTopicContinuationOwner::Surface::BRANCHLESS));
        if (!_mm8NpcOwner->valid() || !_mm8SuccessOwner->valid())
            throw Exception("MM8 question requires both current pending NPC continuation owners");
    }
    _mm8ResourceGeneration = engine->_mm8SessionResources->generation();
    _mm8SessionGeneration = mm8SessionBackingGeneration();
    _mm8MapId = std::to_underlying(engine->_currentLoadedMapId);
    _mm8QuestionPreviousScreen = current_screen_type;
    _mm8PreserveConversation = static_cast<bool>(_mm8NpcOwner);
    _mm8PreviousGamePaused = gameTimer->isPaused();
    _mm8PreviousAnimPaused = animTimer->isPaused();
    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, this);
    current_screen_type = SCREEN_BRANCHLESS_NPC_DIALOG;
    CreateCharacterButtons();
}

GUIWindow_BranchlessDialogue::~GUIWindow_BranchlessDialogue() {
    if (_mm8HouseUnderlay) {
        if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG &&
            (!pGUIWindow_BranchlessDialogue || pGUIWindow_BranchlessDialogue.get() == this))
            current_screen_type = SCREEN_HOUSE;
    } else if (!_mm8Question && !_mm8PreserveConversation) {
        current_screen_type = prev_screen_type;
    } else if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) {
        current_screen_type = _mm8QuestionPreviousScreen;
    }
    keyboardInputHandler->EndTextInput(this);
}

void GUIWindow_BranchlessDialogue::captureMM8HouseUnderlay() {
    if (engine->gameTitle() != GameTitle::MM8 || current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse ||
        !pDialogueWindow || pDialogueWindow->eWindowType != WINDOW_DIALOGUE || !pNPCStats || currentHouseNpc < 0 ||
        std::cmp_greater_equal(currentHouseNpc, houseNpcs.size()) || houseNpcs[currentHouseNpc].type != HOUSE_NPC)
        return;
    const uint64_t generation = window_SpeakInHouse->mm8ConversationGeneration();
    if (!isCurrentMM8NpcConversation(generation))
        return;
    int nativeNpcId = -1;
    for (size_t index = 0; index < pNPCStats->pNPCData.size(); ++index)
        if (houseNpcs[currentHouseNpc].npc == &pNPCStats->pNPCData[index]) {
            nativeNpcId = static_cast<int>(index);
            break;
        }
    if (nativeNpcId < 0)
        return;
    _mm8HouseUnderlay = MM8HouseUnderlay{reinterpret_cast<uintptr_t>(window_SpeakInHouse.get()),
        reinterpret_cast<uintptr_t>(pDialogueWindow.get()), generation, std::to_underlying(window_SpeakInHouse->houseId()),
        nativeNpcId, engine->_currentLoadedMapId};
}

bool GUIWindow_BranchlessDialogue::ownsMM8HouseUnderlayForClose(const MM8HouseUnderlay &underlay) {
    // Addresses are compared only as opaque identities; all dereferences below use current live owners.
    return engine->gameTitle() == GameTitle::MM8 && !pGUIWindow_BranchlessDialogue && current_screen_type == SCREEN_HOUSE &&
        window_SpeakInHouse && pDialogueWindow && pDialogueWindow->eWindowType == WINDOW_DIALOGUE && pNPCStats &&
        reinterpret_cast<uintptr_t>(window_SpeakInHouse.get()) == underlay.houseWindow &&
        reinterpret_cast<uintptr_t>(pDialogueWindow.get()) == underlay.dialogueWindow &&
        window_SpeakInHouse->mm8ConversationGeneration() == underlay.conversationGeneration &&
        isCurrentMM8NpcConversation(underlay.conversationGeneration) &&
        std::to_underlying(window_SpeakInHouse->houseId()) == underlay.houseId &&
        engine->_currentLoadedMapId == underlay.mapId && underlay.nativeNpcId >= 0 &&
        std::cmp_less(underlay.nativeNpcId, pNPCStats->pNPCData.size()) && currentHouseNpc >= 0 &&
        std::cmp_less(currentHouseNpc, houseNpcs.size()) && houseNpcs[currentHouseNpc].type == HOUSE_NPC &&
        houseNpcs[currentHouseNpc].npc == &pNPCStats->pNPCData[underlay.nativeNpcId];
}

bool GUIWindow_BranchlessDialogue::isCurrentMM8Question() const {
    return _mm8Question && _mm8MapId > 0 && engine->gameTitle() == GameTitle::MM8 && engine->_mm8SessionResources &&
        engine->_mm8SessionResources->generation() == _mm8ResourceGeneration &&
        mm8SessionBackingGeneration() == _mm8SessionGeneration &&
        std::to_underlying(engine->_currentLoadedMapId) == _mm8MapId;
}

bool GUIWindow_BranchlessDialogue::ownsMM8NpcBody(const NPCData &npc) const {
    if (!_mm8Question || engine->gameTitle() != GameTitle::MM8 || current_screen_type != SCREEN_BRANCHLESS_NPC_DIALOG ||
        !_mm8NpcOwner || !_mm8NpcOwner->ownsConversationForClose())
        return false;
    // Ownership, not answer/provider compatibility: a stale question still owns its panel until it closes. Never
    // hide another NPC's text merely because an unrelated question window exists.
    const int nativeId = _continuation->context.mm8NpcTopic->nativeNpcId;
    return &npc == &pNPCStats->pNPCData[nativeId];
}

std::unique_ptr<MM8NpcTopicContinuationOwner> GUIWindow_BranchlessDialogue::takeNpcContinuationOwner() {
    return std::move(_mm8NpcOwner);
}

void GUIWindow_BranchlessDialogue::setMM6Question(MM6QuestionDialogue question) {
    _continuation = question.incorrect; // MM6 resumes a prompt closed with Escape with no answer, which is a wrong one.
    _mm6Question = std::move(question);
}

void GUIWindow_BranchlessDialogue::Update() {
    if (_mm8Question) {
        // MM8's question is the body text; the bottom status row contains only the typed answer.
        const int bottom = mm8HudViewport.y + mm8HudViewport.h - 1;
        if (!_mm8Question->question.empty()) {
            GUIFont *bodyFont = assets->pFontArrus.get();
            int height = bodyFont->CalcTextHeight(_mm8Question->question, pViewport.w, 12) + 7;
            if (bottom - height < 8) {
                bodyFont = assets->pFontCreate.get();
                height = bodyFont->CalcTextHeight(_mm8Question->question, pViewport.w, 12) + 7;
            }
            const int width = ui_leather_mm7->width();
            render->DrawQuad2D(ui_leather_mm7, Recti(0, 0, width, height), Recti(8, bottom - height, width, height));
            render->DrawQuad2D(_591428_endcap, {8, bottom - 5 - height});
            DrawText(bodyFont, {12, bottom + 2 - height}, colorTable.White,
                bodyFont->WrapText(_mm8Question->question, pViewport.w, 12), frameRect);
        }
        if (keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
            if (!_mm8QuestionCloseQueued) {
                const bool correct = keyboard_input_status == WINDOW_INPUT_CONFIRMED &&
                    mm8InputStringMatches(keyboardInputHandler->GetTextInput(), _mm8Question->answer1, _mm8Question->answer2);
                if (correct) {
                    _continuation = _mm8Question->success;
                    _mm8NpcOwner.swap(_mm8SuccessOwner);
                }
                _mm8SuccessOwner.reset(); // The unchosen alternative is retired, never left replayable.
                _mm8QuestionCloseQueued = true;
                keyboardInputHandler->EndTextInput(this);
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
            }
            return;
        }
        GUIFont *font = assets->pFontLucida.get();
        const std::string &input = keyboardInputHandler->GetTextInput();
        const int row = mm8HudViewport.y + mm8HudViewport.h + 1; // Native viewport bottom+2, inclusive.
        DrawText(font, {13, row}, colorTable.White, input, frameRect);
        DrawFlashingInputCursor(font->GetLineWidth(input) + 13, row, font, frameRect);
        return; // Ordinary typed characters do not take the PressAnyKey close path below.
    }
    if (current_npc_text.length() > 0 && branchless_dialogue_str.empty())
        branchless_dialogue_str = current_npc_text;

    const bool besideSidebar = window_SpeakInHouse || pDialogueWindow;
    pGUIWindow_BranchlessDialogue->DrawDialoguePanel(branchless_dialogue_str, besideSidebar ? DIALOGUE_PANEL_BESIDE_SIDEBAR : DIALOGUE_PANEL_FULL_VIEW);
    if (game_ui_statusbar)
        render->DrawQuad2D(game_ui_statusbar, {0, 352});

    if (_mm6Question) {
        if (keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
            if (keyboard_input_status == WINDOW_INPUT_CONFIRMED &&
                mm6QuestionMatches(keyboardInputHandler->GetTextInput(), _mm6Question->answer1, _mm6Question->answer2))
                _continuation = _mm6Question->success;
            keyboardInputHandler->EndTextInput(this);
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
            return;
        }
        GUIFont *font = assets->pFontLucida.get();
        const std::string prompt = fmt::format("{} {}", _mm6Question->question, keyboardInputHandler->GetTextInput());
        DrawText(font, {13, mm6HudStatusTextY}, colorTable.White, prompt, frameRect);
        DrawFlashingInputCursor(font->GetLineWidth(prompt) + 13, mm6HudStatusTextY, font, frameRect);
        return;
    }

    // TODO(Nik-RE-dev): this code related to text input in MM6/MM8, revisit
    // this functionality when it's time to support it.
#if 0
    if (pGUIWindow_BranchlessDialogue->keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
        if (pGUIWindow_BranchlessDialogue->keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
            pGUIWindow_BranchlessDialogue->keyboard_input_status = WINDOW_INPUT_NONE;
            GameUI_StatusBar_OnInput(keyboardInputHandler->GetTextInput());
        } else {
            GameUI_StatusBar_ClearInputString();
        }
        releaseBranchlessDialogue();
        return;
    }

    if (pGUIWindow_BranchlessDialogue->opcode() == EVENT_InputString) {
        auto str = fmt::format("{} {}", GameUI_StatusBar_GetInput(), keyboardInputHandler->GetTextInput());
        pGUIWindow_BranchlessDialogue->DrawText(pFontLucida, {13, 357}, colorTable.White, str);
        pGUIWindow_BranchlessDialogue->DrawFlashingInputCursor(pFontLucida->GetLineWidth(str) + 13, 357, pFontLucida);
        return;
    }
#endif

    // Close branchless dialog on any keypress
    if (!keyboardInputHandler->GetTextInput().empty()) {
        keyboardInputHandler->EndTextInput();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }

    // Also close branchless dialog on enter
    if (pGUIWindow_BranchlessDialogue->keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }
}

void startBranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation) {
    if (!pGUIWindow_BranchlessDialogue) {
        if (continuation && continuation->context.mm8NpcTopic) {
            auto window = std::make_unique<GUIWindow_BranchlessDialogue>(opcode, continuation);
            animTimer->setPaused(true);
            gameTimer->setPaused(true);
            pGUIWindow_BranchlessDialogue = std::move(window);
        } else {
            animTimer->setPaused(true);
            gameTimer->setPaused(true);
            pGUIWindow_BranchlessDialogue = std::make_unique<GUIWindow_BranchlessDialogue>(opcode, continuation);
        }
    }
}

void startMM6QuestionDialogue(MM6QuestionDialogue question) {
    if (pGUIWindow_BranchlessDialogue)
        throw std::logic_error("MM6 question dialogue is already open");
    startBranchlessDialogue(EVENT_InputString, std::nullopt);
    pGUIWindow_BranchlessDialogue->setMM6Question(std::move(question));
}

void startMM8QuestionDialogue(MM8QuestionDialogue question) {
    if (pGUIWindow_BranchlessDialogue)
        throw std::logic_error("MM8 question dialogue is already open");
    auto window = std::make_unique<GUIWindow_BranchlessDialogue>(std::move(question));
    animTimer->setPaused(true);
    gameTimer->setPaused(true);
    pGUIWindow_BranchlessDialogue = std::move(window);
}

static void restoreQuestionConversation(const MM8NpcTopicProvenance &origin) {
    auto &npc = pNPCStats->pNPCData.at(origin.nativeNpcId);
    if (origin.surface == MM8NpcTopicSurface::HOUSE) {
        current_screen_type = SCREEN_HOUSE;
        window_SpeakInHouse->setCurrentDialogue(DIALOGUE_OTHER);
        window_SpeakInHouse->reinitDialogueWindow();
        window_SpeakInHouse->initializeNPCDialogueButtons(prepareScriptedNPCDialogueTopics(&npc));
    } else {
        auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        if (!dialogue)
            return;
        current_screen_type = SCREEN_NPC_DIALOGUE;
        dialogue->setDisplayedDialogueType(static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + origin.topicSlot));
        dialogue->DeleteButtons();
        pBtn_ExitCancel = dialogue->CreateButton("NpcDialogue_Exit", {471, 445}, {169, 35}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE), {ui_exit_cancel_button_background});
        const auto topics = prepareScriptedNPCDialogueTopics(&npc);
        for (size_t i = 0; i < topics.size(); ++i)
            dialogue->CreateButton(fmt::format("NpcDialogue_Option{}", i), {480, 160 + static_cast<int>(i) * 30}, {140, 30},
                BUTTON_TYPE_NORMAL, 0, UIMSG_SelectNPCDialogueOption, std::to_underlying(topics[i]), INPUT_ACTION_INVALID, "");
        dialogue->setKeyboardControlGroup(topics.size(), false, 0, 1);
        dialogue->CreateCharacterButtons();
    }
}

void releaseBranchlessDialogue() {
    assert(pGUIWindow_BranchlessDialogue);
    const bool question = pGUIWindow_BranchlessDialogue->_mm8Question.has_value();
    const bool preserve = pGUIWindow_BranchlessDialogue->_mm8PreserveConversation;
    const bool ownsModal = current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG;
    const bool currentQuestion = !question || pGUIWindow_BranchlessDialogue->isCurrentMM8Question();
    const bool previousGamePaused = pGUIWindow_BranchlessDialogue->_mm8PreviousGamePaused;
    const bool previousAnimPaused = pGUIWindow_BranchlessDialogue->_mm8PreviousAnimPaused;
    const auto houseUnderlay = pGUIWindow_BranchlessDialogue->_mm8HouseUnderlay;
    std::optional<EvtContinuation> continuation = pGUIWindow_BranchlessDialogue->continuation();
    auto owner = pGUIWindow_BranchlessDialogue->takeNpcContinuationOwner();
    const bool npc = continuation && continuation->context.mm8NpcTopic.has_value();
    const bool consumed = !npc || (owner && owner->consume(*continuation));
    const bool authorized = consumed && currentQuestion && ownsModal;
    const auto origin = preserve && authorized && owner ? owner->conversationReturn() : std::nullopt;
    pGUIWindow_BranchlessDialogue.reset(); // Also retires the unused question alternative.
    auto closeOwnedConversation = [&] {
        if (!owner || !owner->ownsConversationForClose())
            return; // Query at teardown, not a boolean retained across a resumed callback.
        if (continuation->context.mm8NpcTopic->surface == MM8NpcTopicSurface::HOUSE) {
            pMediaPlayer->Unload();
            window_SpeakInHouse.reset(); // Its Update requires the matching dialogue window to remain live.
        }
        DialogueEnding();
        current_screen_type = SCREEN_GAME;
    };

    if (question || preserve) {
        if (!ownsModal)
            return; // A newer window/screen owns the UI. Never restore this older modal's surface.
        if (preserve && !origin) {
            closeOwnedConversation(); // Teardown ownership never authorizes event effects or restoration.
            return;
        }
        current_screen_type = SCREEN_GAME; // Only the private consumed NPC owner can enter its captured later step.
        if (authorized && continuation) {
            const auto previousScope = mm8QuestionReturnScope;
            mm8QuestionReturnScope = origin;
            ScopeGuard finish([&] { mm8QuestionReturnScope = previousScope; });
            if (npc)
                owner->resume();
            else
                runEvent(continuation->context, continuation->step);
        } else {
            engine->_statusBar->setEvent("This question is no longer available.");
        }
        // A resumed script may yield another modal, start travel, or open another NPC conversation. Only the still
        // owned original conversation can be restored; neither receipt freshness nor a raw saved pointer suffices.
        if (origin) {
            if (const auto returned = owner->conversationReturn()) {
                restoreQuestionConversation(*returned);
                gameTimer->setPaused(previousGamePaused);
                animTimer->setPaused(previousAnimPaused);
            } else {
                closeOwnedConversation(); // Travel can invalidate restoration while the old UI still needs retiring.
            }
        } else if (current_screen_type == SCREEN_GAME && !pGUIWindow_BranchlessDialogue) {
            gameTimer->setPaused(previousGamePaused);
            animTimer->setPaused(previousAnimPaused);
        }
        return;
    }

    if (houseUnderlay) {
        if (!ownsModal || !GUIWindow_BranchlessDialogue::ownsMM8HouseUnderlayForClose(*houseUnderlay))
            return; // A newer conversation/screen owns the UI; this record carries no event authority.
        pMediaPlayer->Unload();
        if (!GUIWindow_BranchlessDialogue::ownsMM8HouseUnderlayForClose(*houseUnderlay))
            return;
        window_SpeakInHouse.reset(); // Retire its Update before clearing the dialogue it requires.
        DialogueEnding();
        current_screen_type = SCREEN_GAME;
        return;
    }

    DialogueEnding();
    current_screen_type = SCREEN_GAME;
    if (continuation && authorized) {
        if (npc)
            owner->resume();
        else
            runEvent(continuation->context, continuation->step);
    } // Either path can open another dialogue, so nothing may run after it.
}
