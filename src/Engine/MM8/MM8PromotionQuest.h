#pragma once

#include "Engine/Evt/EvtContext.h"

namespace mm8 {

/**
 * Internal synchronous gateway only. Known registered promotion routes either finish or refuse as handled.
 * Requires the actual private active NPC dispatch; no delayed ticket, continuation or public guard bypass exists.
 * Publication covers only the staged quest fields. Post-commit feedback supports observational/non-destructive
 * observers, not destruction of the live Party/provider from inside existing compound speech/audio helpers.
 */
MM8NpcTopicEventResult tryPromotionQuest(const EvtContext &context, int startStep);

} // namespace mm8
