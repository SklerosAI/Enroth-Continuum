#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Engine/Evt/EvtContext.h"
#include "Engine/MM8/MM8CharacterClass.h"

class EvtProgram;

namespace mm8 {

/** Static binding scope, separate from the live resource/session/conversation generations checked by dispatch. */
struct PromotionQuestScope {
    GameTitle title = GameTitle::MM8;
    EvtSource source = EVT_SOURCE_GLOBAL;
    int eventId = 0;
    int nativeNpcId = -1;
    MM8NpcTopicSurface surface = MM8NpcTopicSurface::HOUSE;
    int surfaceHouseId = 0;
    int npcHouseId = 0;
    int loadedMapId = 0;
    int topicSlot = -1;
    std::string mapFilename;
    bool operator==(const PromotionQuestScope &) const = default;
};

enum class PromotionQuestRole {
    PROMOTION_QUEST_ROLE_UNSPECIFIED,
    PROMOTION_QUEST_ROLE_PROMOTE,
    PROMOTION_QUEST_ROLE_HONORARY,
};

/** Registered sources only. Native participants keep the native route's own comparison/assignment semantics. */
struct PromotionQuestParticipantDefinition {
    ClassFormIdentity source;
    PromotionQuestRole role = PromotionQuestRole::PROMOTION_QUEST_ROLE_UNSPECIFIED;
    std::optional<ClassFormIdentity> target; // Required for PROMOTE, forbidden for HONORARY.
};

struct PromotionQuestBindingDefinition {
    PromotionQuestScope scope;
    std::vector<PromotionQuestParticipantDefinition> participants;
};

struct PromotionQuestParticipantBinding {
    ClassFormIdentity source;
    PromotionQuestRole role;
    std::optional<ClassFormTransitionPlan> promotion;
};

/**
 * Detached immutable, copied admission for the first audited initial/follow-up route pair only.
 * Exact selected decoded signatures of both global routes and actual NPC/room/map/column scope are owned by value.
 * No live globals, factory defaults, shadow aliases, quest effects, callbacks, RNG or class-file activation.
 * An empty catalog is explicitly inactive. A nonempty catalog requires both routes, with independent role lists.
 */
class PromotionQuestBindingCatalog {
 public:
    PromotionQuestBindingCatalog(GameTitle title, const ClassFormCatalog &forms, const EvtProgram &globalProgram,
                                std::span<const PromotionQuestBindingDefinition> definitions);
    bool empty() const noexcept;
    /** Throws for unknown scope, changed program, unbound source/version/shadow or a native source. */
    const PromotionQuestParticipantBinding &resolve(const PromotionQuestScope &scope, const EvtProgram &globalProgram,
                                                    const ClassFormIdentity &source) const &;
    const PromotionQuestParticipantBinding &resolve(const PromotionQuestScope &, const EvtProgram &,
                                                    const ClassFormIdentity &) const && = delete;

 private:
    struct State;
    std::shared_ptr<const State> _state;
};

} // namespace mm8
