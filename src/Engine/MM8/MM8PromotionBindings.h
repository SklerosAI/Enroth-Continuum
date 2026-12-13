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

enum class PromotionQuestFamily { KNIGHT, CLERIC, TROLL, MINOTAUR, VAMPIRE, DRAGON, DARK_ELF, LICH };

struct PromotionQuestRouteSite {
    int nativeNpcId;
    MM8NpcTopicSurface surface;
    int surfaceHouseId;
    int npcHouseId;
    int loadedMapId;
    int topicSlot;
    std::string_view mapFilename;
    int sourceAuthoredHouseId; // Original definition identity, separate from the current scene's NPC.house.
    int sourceAuthoredEventId; // Original selected NPC table value, not necessarily this reward event.
};

struct PromotionQuestRouteProfile {
    int eventId;
    std::span<const PromotionQuestRouteSite> sites; // Static compiled definitions; never borrowed from caller input.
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

enum class PromotionQuestTerminalRecipientPolicy { FIXED_FIFTH, PARTY_ALWAYS, PARTY_AFTER_FIFTH_PROMOTION };
enum class PromotionQuestInitialStoryPolicy { NONE, KNIGHT_Q22, DRAGON_Q22_OVERRIDES_Q21 };

enum class PromotionQuestInitialItemPolicy { ORDERED_GATES, DUAL_PRESENCE };
/** Four finite presence patterns for the compiled dual-item reply contract. */
enum class PromotionQuestItemPresence : uint8_t { NEITHER = 0, FIRST_ONLY = 1, SECOND_ONLY = 2, BOTH = 3 };

struct PromotionQuestItemGate {
    int itemId = 0;
    int comparisonStep = 0;
    int missingReplyStep = 0;
};

struct PromotionQuestItemRemoval {
    int itemId = 0;
    int instructionOffset = 0; // Relative to each compiled initial recipient block.
};

struct PromotionQuestTerminalItemRemoval {
    int itemId = 0;
    int instructionStep = 0;
};

/** Immutable mechanics of eight audited families, never a caller-supplied EVT adapter description. */
struct PromotionQuestFamilyProfile {
    PromotionQuestFamily family;
    PromotionQuestRouteProfile initial;
    PromotionQuestRouteProfile followup;
    int bootstrapEvent; //0 when no separate bootstrap is sealed.
    int nativeSourceClass;
    int nativeTargetClass;
    int promotionAward;
    int honoraryAward;
    PromotionQuestInitialStoryPolicy initialStoryPolicy = PromotionQuestInitialStoryPolicy::NONE;
    PromotionQuestTerminalRecipientPolicy questSubtractRecipient = PromotionQuestTerminalRecipientPolicy::FIXED_FIFTH;
    PromotionQuestInitialItemPolicy initialItemPolicy = PromotionQuestInitialItemPolicy::ORDERED_GATES;
    std::array<int, 4> initialItemPresenceReplySteps = {-1, -1, -1, -1};
    int visibilityItem = 0; // Offer predicate only; execution uses ordered initialItemGates.
    std::array<PromotionQuestItemGate, 2> initialItemGates = {};
    size_t initialItemGateCount = 0;
    std::array<PromotionQuestItemRemoval, 2> promotionItemRemovals = {};
    size_t promotionItemRemovalCount = 0;
    std::array<PromotionQuestTerminalItemRemoval, 2> terminalItemRemovals = {};
    size_t terminalItemRemovalCount = 0;
    int recipientItem = 0; // Lich selected-body/held jar prechecks use the sealed original branch shape.
    int initialRecipientItemMissingReplyStep = -1;
    int followupRecipientItemMissingReplyStep = -1;
    int activeQuest;
    int visibleQuest; //0 without an independent quest-bit visibility condition.
    int completionQuest = 0;
    int completionQuestAddStep = -1;
    int secondaryCompletionQuest = 0;
    int secondaryCompletionQuestAddStep = -1;
    std::array<PromotionQuestTopicAddress, 3> observedTopics;
    size_t observedTopicCount;
    std::array<PromotionQuestTopicWrite, 2> initialTopicWrites;
    size_t initialTopicWriteCount;
    uint64_t promotionExperience;
    uint64_t honoraryExperience;
    int initialInstructionCount;
    int initialBlockStart;
    int initialBlockStride;
    int initialLastHonoraryJumpTarget;
    int initialQuestSubtractStep;
    int initialSuccessReplyStep;
    int initialAlternateReplyStep; //-1 without an alternate compiled story reply.
    int followupInstructionCount;
    int followupMissingReplyStep;
    int followupSuccessReplyStep;
    int followupBlockStart = 6;
    int followupBlockStride = 6;
    int followupQuestSubtractStep = -1; // Dark Elf clears its active quest before the later-member reward blocks.
    int bootstrapInstructionCount;
    int bootstrapReplyStep; //-1 without a bootstrap.
    bool cauriRescueOrder = false; // Exact independently audited GF variant, not an extensible script policy.
};

const PromotionQuestFamilyProfile &promotionQuestFamilyProfile(PromotionQuestFamily family, const EvtProgram *program = nullptr);
/** Exact immutable scope for an adapted reward event; throws for unknown events including recruit offer612. */
const PromotionQuestRouteProfile &promotionQuestRouteProfile(int eventId, const EvtProgram *program = nullptr);
/** Adapted reward routes only. Bootstraps remain native and are sealed through their family profiles. */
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

/** Pure exact compiled-site lookup only; grants no live dispatch, continuation or conversation authority. */
const PromotionQuestRouteSite &promotionQuestRouteSite(const PromotionQuestScope &scope, const EvtProgram *program = nullptr);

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
 * Detached immutable admission for complete Knight, Cleric, Troll, Minotaur, Vampire, Dragon, Dark Elf and/or Lich families.
 * Exact selected decoded signatures of both global routes and actual NPC/room/map/column scope are owned by value.
 * No live globals, factory defaults, shadow aliases, quest effects, callbacks, RNG or class-file activation.
 * Each admitted family requires every compiled site of both routes, with independent explicit roles.
 * Original Knight pairs remain valid without relocation authority. Any relocated Knight site requires all seven sites. Cleric, Minotaur, Vampire and Lich additionally seal their native bootstraps.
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
