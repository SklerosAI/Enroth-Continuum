#pragma once

#include <memory>

#include "Engine/Evt/EvtContext.h"

struct MM8NpcTopicContinuationReceipt;
class MM8NpcTopicContinuationOwner;

/**
 * An event paused on a dialogue.
 */
struct EvtContinuation {
    EvtContinuation(EvtContext context, int step) : context(context), step(step) {}

    EvtContext context;
    int step; // Step the event resumes from.

 private:
    friend EvtContinuation makeEvtContinuation(EvtContext context, int step);
    friend class MM8NpcTopicContinuationOwner;
    std::shared_ptr<MM8NpcTopicContinuationReceipt> _mm8NpcReceipt;
};
