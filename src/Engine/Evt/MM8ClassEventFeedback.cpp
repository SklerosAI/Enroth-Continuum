#include "MM8ClassEventFeedback.h"

#include <cstdint>
#include <memory>
#include <optional>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtContext.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Exception.h"

struct MM8ClassEventFeedback::State {
    const Engine *selectedEngine;
    uint64_t execution;
    uint64_t conversation;
    MapId map;
    ScreenType screen;
    GameState gameState;
    const GUIWindow *dialogue;
    const GUIWindow_House *house;
    uint64_t houseConversation;
    const GUIWindow_BranchlessDialogue *modal;
    std::optional<MM8NpcTopicProvenance> topic;

    bool current() const {
        if (engine != selectedEngine || !engine || engine->gameTitle() != GameTitle::MM8 ||
            mm8EventExecutionRevision() != execution || currentMM8NpcConversationGeneration() != conversation ||
            engine->_currentLoadedMapId != map || engine->_pendingTransition || current_screen_type != screen || uGameState != gameState ||
            pDialogueWindow.get() != dialogue || window_SpeakInHouse.get() != house ||
            pGUIWindow_BranchlessDialogue.get() != modal ||
            (house && window_SpeakInHouse->mm8ConversationGeneration() != houseConversation))
            return false;
        if (topic) {
            EvtContext context(EVT_SOURCE_GLOBAL, topic->expectedEventId);
            context.mm8NpcTopic = topic;
            return isCurrentMM8NpcTopicContext(context);
        }
        return true;
    }
};

MM8ClassEventFeedback::MM8ClassEventFeedback(const EvtContext *context) {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        throw Exception("MM8 native class feedback needs the selected MM8 engine");
    _state = std::make_unique<State>(State{engine, mm8EventExecutionRevision(), currentMM8NpcConversationGeneration(),
        engine->_currentLoadedMapId, current_screen_type, uGameState, pDialogueWindow.get(), window_SpeakInHouse.get(),
        window_SpeakInHouse ? window_SpeakInHouse->mm8ConversationGeneration() : 0,
        pGUIWindow_BranchlessDialogue.get(),
        context && isCurrentMM8NpcTopicContext(*context) ? context->mm8NpcTopic : std::nullopt});
}

MM8ClassEventFeedback::~MM8ClassEventFeedback() = default;

bool MM8ClassEventFeedback::deliver(const mm8::CharacterClassTransaction &transaction, std::span<const size_t> selected,
                                   bool set, bool reloadLich) const noexcept {
    try {
        const auto current = [&] { return _state->current() && transaction.committedStillCurrent(); };
        for (size_t roster : selected) {
            if (!current())
                return false;
            if (reloadLich) {
                // Compatibility mode may select inactive retained zero. It has no occupied portrait to reload.
                if (const auto slot = pParty->pCharacters.activeIndexForRoster(roster)) {
                    GameUI_ReloadPlayerPortraits(*slot, pParty->pCharacters.rosterAt(roster).uCurrentFace);
                    if (!current())
                        return false;
                }
            }
            if (set)
                pParty->pCharacters.rosterAt(roster).PlayAwardSound_Anim();
            else
                pParty->pCharacters.rosterAt(roster).PlayAwardSound_Anim97();
            if (!current())
                return false;
        }
        return true;
    } catch (...) {
        return false; // Presentation cannot retry committed gameplay or resume an obsolete invocation.
    }
}
