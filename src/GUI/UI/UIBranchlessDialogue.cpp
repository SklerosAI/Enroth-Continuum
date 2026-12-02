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
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Viewport.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/Exception.h"

GUIWindow_BranchlessDialogue::GUIWindow_BranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation)
    : GUIWindow(WINDOW_GREETING_NPC, {0, 0}, render->GetRenderDimensions()), _opcode(opcode), _continuation(continuation) {
    if (_continuation && _continuation->context.mm8NpcTopic) {
        _mm8NpcOwner.reset(new MM8NpcTopicContinuationOwner(*_continuation, MM8NpcTopicContinuationOwner::Surface::BRANCHLESS));
        if (!_mm8NpcOwner->valid())
            throw Exception("MM8 NPC prompt has no current pending continuation owner");
    }
    prev_screen_type = current_screen_type;
    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, this);
    current_screen_type = SCREEN_BRANCHLESS_NPC_DIALOG;

    CreateCharacterButtons();
}

GUIWindow_BranchlessDialogue::~GUIWindow_BranchlessDialogue() {
    current_screen_type = prev_screen_type;
    keyboardInputHandler->EndTextInput(this);
}

std::unique_ptr<MM8NpcTopicContinuationOwner> GUIWindow_BranchlessDialogue::takeNpcContinuationOwner() {
    return std::move(_mm8NpcOwner);
}

void GUIWindow_BranchlessDialogue::setMM6Question(MM6QuestionDialogue question) {
    _continuation = question.incorrect; // MM6 resumes a prompt closed with Escape with no answer, which is a wrong one.
    _mm6Question = std::move(question);
}

void GUIWindow_BranchlessDialogue::Update() {
    if (current_npc_text.length() > 0 && branchless_dialogue_str.empty())
        branchless_dialogue_str = current_npc_text;

    pGUIWindow_BranchlessDialogue->DrawDialoguePanel(branchless_dialogue_str);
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

void releaseBranchlessDialogue() {
    assert(pGUIWindow_BranchlessDialogue);
    std::optional<EvtContinuation> continuation = pGUIWindow_BranchlessDialogue->continuation();
    auto owner = pGUIWindow_BranchlessDialogue->takeNpcContinuationOwner();
    const bool npc = continuation && continuation->context.mm8NpcTopic.has_value();
    const bool authorized = !npc || (owner && owner->consume(*continuation));
    pGUIWindow_BranchlessDialogue.reset();
    DialogueEnding();
    current_screen_type = SCREEN_GAME;
    if (continuation && authorized) {
        if (npc) {
            owner->resume();
        } else {
            runEvent(continuation->context, continuation->step);
        }
    } // Either path can open another dialogue, so nothing may run after it.
}

