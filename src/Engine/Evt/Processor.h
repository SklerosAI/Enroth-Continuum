#pragma once

#include <memory>
#include <optional>
#include <string>
#include <cstdint>

#include "Engine/Evt/EvtContext.h"

struct MM8DateSchedule;
struct NPCData;
struct EvtContinuation;
class GUIWindow_BranchlessDialogue;
class GUIWindow_IndoorEntryExit;

/** Copied live native date bank; separate from periodic map timer vectors and their lifetime. */
MM8DateSchedule snapshotMM8DateSchedule();
/** Checks consumed calendar/dispatch fields before publishing a copied bank. No callbacks or clock changes. */
void restoreMM8DateSchedule(const MM8DateSchedule &schedule);
/** Actual new-session reset only; ordinary map leave/load must preserve the bank. */
void resetMM8DateSchedule();
/** Implements the native first-matching-ID operation with checked dispatch widths before enabling. */
void enableMM8DateTimer(uint32_t nativeId, bool on);

/**
 * @offset 0x4613C4
 */
void initDecorationEvents();

/**
 * @offset 0x46CC4B
 */
void checkDecorationEvents();

/** Process-local MM8 execution revision. A changed value cancels stale feedback; it grants no dispatch/resume authority. */
uint64_t mm8EventExecutionRevision() noexcept;
/** Mark actual MM8 execution or a direct native class mutation before effects. Overflow refuses; never reset on session load. */
void noteMM8EventExecution();

/**
 * @param context                       Event to run, and what it runs for.
 * @param startStep                     Step to start from.
 */
void runEvent(EvtContext context, int startStep = 0);
/** Actual NPC gateway result. The void wrapper discards this without changing legacy event callers. */
MM8NpcTopicEventResult runEventWithResult(EvtContext context, int startStep = 0);

/**
 * @param eventId                       Global event behind an NPC's scripted topic.
 * @return                              Whether the topic is listed in the NPC's dialogue.
 */
bool canShowTopic(int eventId);
/** Uses the same event gateway with optional explicit NPC provenance. Stale supplied provenance hides the topic. */
bool canShowTopic(EvtContext context);
/** Actual selected street/room NPC only. A failed builder never authorizes an unscoped NPC event fallback. */
std::optional<EvtContext> makeMM8NpcTopicContext(const NPCData &npc, int topicSlot);
/** Checks supplied native identity/topic/surface/map/resource values against the current selected conversation. */
bool isCurrentMM8NpcTopicContext(const EvtContext &context);
/**
 * Deny-only structural class-write policy for the current selected MM8 function and possible recipients.
 * Call before continuation UI effects as well as execution. True grants no dispatch or continuation authority.
 * Unsupported native class-writing functions with possible registered participants refuse as a whole invocation;
 * compare-only functions and other titles are unchanged. This does not roll back earlier invocations/yields.
 */
bool isMM8ClassEventAdmitted(const EvtContext &context);
/** Read-only internal authority proof: public/copied provenance alone cannot mint an active dispatch lease. */
bool isActiveMM8NpcTopicDispatch(const EvtContext &context);
/** Concrete NPC window owners begin/end copied epochs. An older owner's close cannot end a newer conversation. */
uint64_t beginMM8NpcConversation();
void endMM8NpcConversation(uint64_t generation);
/** Current concrete MM8 NPC owner epoch, or zero. Read-only identity fence; never event or continuation authority. */
uint64_t currentMM8NpcConversationGeneration() noexcept;
/** Read-only teardown check. Only a different nonzero active MM8 epoch supersedes an old concrete owner. */
bool isMM8NpcConversationSuperseded(uint64_t generation);
/** Read-only concrete presentation identity, never dispatch or continuation authority. */
bool isCurrentMM8NpcConversation(uint64_t generation);
/** Captures an NPC resume receipt only while the actual validated event dispatch is active. */
EvtContinuation makeEvtContinuation(EvtContext context, int step);

/** One pending UI owner, never constructible from an arbitrary context or a public resume flag. */
class MM8NpcTopicContinuationOwner {
 public:
    ~MM8NpcTopicContinuationOwner();
    bool valid() const;
    /** Consume once before modal close, placement, sound or event effects. Tampering/staleness consumes the attempt. */
    bool consume(const EvtContinuation &continuation);
    /** After a confirmed modal close, revalidate and resume the immutable captured event once. */
    bool resume();

 private:
    friend class GUIWindow_BranchlessDialogue;
    friend class GUIWindow_IndoorEntryExit;
    friend void releaseBranchlessDialogue();
    /** Private value proof for the matching still-live NPC UI. It grants no event/resume authority. */
    std::optional<MM8NpcTopicProvenance> conversationReturn() const;
    /** Teardown ownership only, independent of event compatibility. It never authorizes a stale continuation. */
    bool ownsConversationForClose() const;
    enum class Surface { BRANCHLESS, ENTRY_EXIT };
    MM8NpcTopicContinuationOwner(const EvtContinuation &continuation, Surface surface);
    struct State;
    std::unique_ptr<State> _state;
};

bool hasEventHint(int eventId);
std::string getEventHintString(int eventId);

void onMapLoad();
void onMapLeave();
void onTimer();
