#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Evt/EvtContext.h"
#include "Engine/MM8/MM8CharacterClass.h"

class EvtProgram;

namespace mm8 {

enum class PromotionQuestFamily { KNIGHT, CLERIC, TROLL };

struct PromotionQuestRouteProfile {
    int eventId;
    int nativeNpcId;
    int surfaceHouseId;
    int npcHouseId;
    int loadedMapId;
    int topicSlot;
    std::string_view mapFilename;
    int sourceAuthoredEventId; // Original selected NPC table value, not necessarily this reward event.
};

struct PromotionQuestTopicAddress {
    int nativeNpcId = 0;
    int topicSlot = -1;
    bool operator==(const PromotionQuestTopicAddress &) const = default;
};

struct PromotionQuestTopicWrite {
    PromotionQuestTopicAddress address;
    int eventId = 0;
    int instructionStep = 0;
};

/** Immutable mechanics of three audited families, never a caller-supplied EVT adapter description. */
struct PromotionQuestFamilyProfile {
    PromotionQuestFamily family;
    PromotionQuestRouteProfile initial;
    PromotionQuestRouteProfile followup;
    int bootstrapEvent; //0 when no separate bootstrap is sealed.
    int nativeSourceClass;
    int nativeTargetClass;
    int promotionAward;
    int honoraryAward;
    int questItem;
    int activeQuest;
    int visibleQuest; //0 for the Cleric's item-based visibility, not a quest-bit condition.
    std::array<PromotionQuestTopicAddress, 2> observedTopics;
    size_t observedTopicCount;
    std::array<PromotionQuestTopicWrite, 2> initialTopicWrites;
    size_t initialTopicWriteCount;
    uint64_t promotionExperience;
    uint64_t honoraryExperience;
    int initialInstructionCount;
    int initialBlockStart;
    int initialBlockStride;
    int initialQuestSubtractStep;
    int initialMissingReplyStep; //-1 for Troll, which has no item gate/missing-item response.
    int initialSuccessReplyStep;
    int initialAlternateReplyStep; //-1 outside the Knight's quest22 branch.
    int followupInstructionCount;
    int followupMissingReplyStep;
    int followupSuccessReplyStep;
    int bootstrapInstructionCount;
    int bootstrapReplyStep; //-1 without a bootstrap.
};

const PromotionQuestFamilyProfile &promotionQuestFamilyProfile(PromotionQuestFamily family);
/** Exact immutable scope for an adapted reward event; throws for unknown events including recruit offer612. */
const PromotionQuestRouteProfile &promotionQuestRouteProfile(int eventId);
/** Adapted reward routes only. Bootstrap78 remains native and is sealed through its Cleric family profile. */
std::optional<PromotionQuestFamily> promotionQuestFamilyForEvent(int eventId) noexcept;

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
 * Detached immutable admission for complete Knight, Cleric and/or Troll initial/follow-up route pairs.
 * Exact selected decoded signatures of both global routes and actual NPC/room/map/column scope are owned by value.
 * No live globals, factory defaults, shadow aliases, quest effects, callbacks, RNG or class-file activation.
 * Each admitted family requires both routes with independent roles. Cleric additionally seals its native bootstrap.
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
