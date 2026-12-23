#pragma once

#include <cstdint>
#include <string>
#include <span>

#include "Engine/PartyEnums.h"

#include "GUI/GUIWindow.h"

class Actor;
struct EvtContext;

enum class DialogWindowType {
    /** This one doesn't seem to be used on MM7, only creates the profession details & hire/fire topics. */
    DIALOG_WINDOW_HIRE_FIRE_SHORT = 1,

    /** Creates all appropriate dialog options, including scripted ones. */
    DIALOG_WINDOW_FULL = 3,
};
using enum DialogWindowType;

class GUIWindow_Dialogue : public GUIWindow {
 public:
    explicit GUIWindow_Dialogue(DialogWindowType type);
    virtual ~GUIWindow_Dialogue();

    void setDisplayedDialogueType(DialogueId type) {
        _displayedDialogue = type;
    }

    DialogueId displayedDialogueType() {
        return _displayedDialogue;
    }

    virtual void Update() override;

    /** Refresh only the same validated MM8 street owner, retaining its reward reply and conversation epoch. */
    void refreshMM8ScriptedTopics(const EvtContext &context);

 protected:
    DialogueId _displayedDialogue = DIALOGUE_MAIN;
    GraphicsImage *_dialogueBackground = nullptr;

 private:
    void initializeTopicButtons(std::span<const DialogueId> optionList);

 private:
    uint64_t _mm8ConversationGeneration = 0;
};

void initializeNPCDialogue(int npcId, int bPlayerSaysHello, Actor *actor = nullptr);

void selectNPCDialogueOption(DialogueId option);

extern int speakingNpcId;

/**
 * @param alignment                     Party alignment.
 * @return                              Background drawn under the right panel frame, or `nullptr` in MM8. MM8's
 *                                      frame is opaque, and MM8 ships no `evt02` art and MM8-Rel.exe never asks for it.
 */
GraphicsImage *dialogueBackground(PartyAlignment alignment);

GraphicsImage *npcDialoguePortrait(int portraitId);
