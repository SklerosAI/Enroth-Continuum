#pragma once

#include <cstdint>
#include <optional>
#include <memory>

#include "Engine/Evt/EvtEnums.h"
#include "Engine/Pid.h"

struct EvtContinuation;
struct MM8NpcEventDispatchAuthority;
struct MM8NpcTopicEventResult;
class MM8NpcTopicContinuationOwner;

enum class MM8NpcTopicSurface { STREET, HOUSE };

/** Copied native topic provenance. No borrowed NPC, house window, body or resource pointers. */
struct MM8NpcTopicProvenance {
    int nativeNpcId = -1;
    MM8NpcTopicSurface surface = MM8NpcTopicSurface::STREET;
    int surfaceHouseId = 0; // Actual selected room, not an inference from the NPC table.
    int npcHouseId = 0; // Separate live NPC movement fence.
    int loadedMapId = 0;
    int topicSlot = -1; // Zero-based native dialogue column0..5.
    int expectedEventId = 0;
    uint64_t resourceGeneration = 0;
    uint64_t sessionGeneration = 0;
    uint64_t conversationGeneration = 0;
    bool operator==(const MM8NpcTopicProvenance &) const = default;
};

/**
 * Which event runs, and what it runs for.
 */
struct EvtContext {
    EvtContext() = default;
    EvtContext(EvtSource source, int eventId, Pid objectPid = Pid(), bool duringMapLoad = false,
               int actingCharacterIndex = -1)
        : source(source), eventId(eventId), objectPid(objectPid), duringMapLoad(duringMapLoad),
          actingCharacterIndex(actingCharacterIndex) {}

    EvtSource source = EVT_SOURCE_MAP;
    int eventId = 0;

    /** Face or decoration that triggered the event, or empty when none did. */
    Pid objectPid;

    /** The loading screen is still up, so status texts are dropped and an NPC dialogue waits for the first frame,
     * like Archibald's on entering MM7's Land of the Giants, out12.evt event 1. */
    bool duringMapLoad = false;

    /** MM7 Telekinesis caster, 0-based. Replaces CHOOSE_ACTIVE only; -1 keeps ordinary event targeting. */
    int actingCharacterIndex = -1;

    /** Present only for a concrete MM8 NPC topic. Gateways revalidate it before visibility or event execution. */
    std::optional<MM8NpcTopicProvenance> mm8NpcTopic;

 private:
    friend MM8NpcTopicEventResult runEventWithResult(EvtContext context, int startStep);
    friend bool isActiveMM8NpcTopicDispatch(const EvtContext &context);
    friend EvtContinuation makeEvtContinuation(EvtContext context, int step);
    friend class MM8NpcTopicContinuationOwner;
    std::shared_ptr<MM8NpcEventDispatchAuthority> _mm8NpcDispatch;
};

/** A handled scoped quest stops the ordinary UI/event tail. postContext is a value fence, never a resume lease. */
struct MM8NpcTopicEventResult {
    bool scopedPromotionHandled = false;
    std::optional<EvtContext> postContext;
};
