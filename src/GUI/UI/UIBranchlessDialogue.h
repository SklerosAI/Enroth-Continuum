#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "Engine/Evt/EvtContinuation.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/MapEnums.h"

#include "GUI/GUIWindow.h"

class MM8NpcTopicContinuationOwner;

struct MM6QuestionDialogue {
    std::string question;
    std::string answer1;
    std::string answer2;
    EvtContinuation success;
    EvtContinuation incorrect;
};

/** Copied, localized MM8 prompt/answers. Neither string bank is borrowed across the input yield. */
struct MM8QuestionDialogue {
    std::string question;
    std::string answer1;
    std::string answer2;
    EvtContinuation success;
    EvtContinuation incorrect;
};

class GUIWindow_BranchlessDialogue : public GUIWindow {
 public:
    GUIWindow_BranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation);
    explicit GUIWindow_BranchlessDialogue(MM8QuestionDialogue question);
    virtual ~GUIWindow_BranchlessDialogue();

    virtual void Update() override;

    EvtOpcode opcode() const {
        return _opcode;
    }

    [[nodiscard]] std::optional<EvtContinuation> continuation() const {
        return _continuation;
    }

    void setMM6Question(MM6QuestionDialogue question);
    const MM8QuestionDialogue *mm8Question() const noexcept { return _mm8Question ? &*_mm8Question : nullptr; }
    bool isCurrentMM8Question() const;
    /** Whether this pending question owns the body of the actual underlying native NPC conversation. */
    bool ownsMM8NpcBody(const NPCData &npc) const;
    std::unique_ptr<MM8NpcTopicContinuationOwner> takeNpcContinuationOwner();

 private:
    friend void releaseBranchlessDialogue();
    /** Teardown identity only. This cannot authorize an event, continuation or conversation restoration. */
    struct MM8HouseUnderlay {
        uintptr_t houseWindow = 0;
        uintptr_t dialogueWindow = 0;
        uint64_t conversationGeneration = 0;
        int houseId = 0;
        int nativeNpcId = -1;
        MapId mapId = MAP_INVALID;
    };
    void captureMM8HouseUnderlay();
    static bool ownsMM8HouseUnderlayForClose(const MM8HouseUnderlay &underlay);

    EvtOpcode _opcode = EVENT_Invalid;
    std::optional<EvtContinuation> _continuation;
    std::optional<MM6QuestionDialogue> _mm6Question;
    std::unique_ptr<MM8NpcTopicContinuationOwner> _mm8NpcOwner;
    std::optional<MM8QuestionDialogue> _mm8Question;
    std::unique_ptr<MM8NpcTopicContinuationOwner> _mm8SuccessOwner;
    uint64_t _mm8ResourceGeneration = 0;
    uint64_t _mm8SessionGeneration = 0;
    int _mm8MapId = 0;
    bool _mm8QuestionCloseQueued = false;
    ScreenType _mm8QuestionPreviousScreen = SCREEN_GAME;
    bool _mm8PreserveConversation = false;
    bool _mm8PreviousGamePaused = false;
    bool _mm8PreviousAnimPaused = false;
    std::optional<MM8HouseUnderlay> _mm8HouseUnderlay;
};

/**
 * @param opcode                        Command that opens the dialogue, `EVENT_PressAnyKey` or `EVENT_InputString`, or `EVENT_Invalid` for an
 *                                      NPC's catchphrase.
 * @param continuation                  Event paused on the dialogue, or none for a catchphrase.
 */
void startBranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation);

/** Opens an MM6 password prompt, resuming only after confirmation. */
void startMM6QuestionDialogue(MM6QuestionDialogue question);

/** Opens an MM8 question with separate body prompt/input row and two privately owned continuations. */
void startMM8QuestionDialogue(MM8QuestionDialogue question);

/**
 * Closes the dialogue and resumes its owned event, if any. MM8 questions restore only their still-owned NPC surface.
 */
void releaseBranchlessDialogue();
