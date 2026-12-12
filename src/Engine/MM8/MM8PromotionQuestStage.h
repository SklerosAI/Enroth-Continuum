#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/Objects/Inventory.h"

namespace mm8 {

struct PromotionQuestAwards {
    bool promotion = false; // The selected family's native award, independent of shared MM7 AwardId names.
    bool honorary = false;
    bool operator==(const PromotionQuestAwards &) const = default;
};

/** Projection of an already admitted MM8 retained owner, not a new character/session admission API. */
struct PromotionQuestRecipient {
    size_t rosterIndex = 0;
    std::string instanceId;
    ClassFormIdentity identity;
    uint64_t experience = 0;
    PromotionQuestAwards awards;
    CharacterInventory inventory;
};

/**
 * Complete field domain read by this narrow route. Rows are exactly occupied1..5 plus native storage0 if inactive.
 * Inventories/items already have their selected MM8 ownership; the real native reset is prepared on their copies.
 * Award text presence is copied selected-resource metadata, not a fallback text definition.
 */
struct PromotionQuestSnapshot {
    PromotionQuestFamily family = PromotionQuestFamily::KNIGHT;
    std::vector<PromotionQuestRecipient> recipients;
    std::vector<size_t> occupiedRosterIds;
    Item heldItem;
    bool fixEmptyTargets = true;
    int activeIndex = 0; // Occupied UI member, -1 when none. Item removal is independent of the EVT selector.
    bool quest21 = false; // Read only by the compiled Dragon story reply policy.
    bool quest22 = false; // Knight/Dragon story input; false when initialStoryPolicy is NONE.
    bool activeQuest = false; // Same physical bit as visibleQuest when the compiled IDs coincide.
    bool completionQuest = false;
    bool completionQuestHasText = false;
    bool secondaryCompletionQuest = false;
    bool secondaryCompletionQuestHasText = false;
    bool questBookFlashing = false; // Only read for families with an explicit completion quest.
    bool visibleQuest = false; // Knight/Troll quest-bit visibility, false for item-based families.
    std::array<int, 3> npcTopics = {}; // Values ordered by profile.observedTopics; unused entries are zero.
    bool cauriRescueOrder = false; // Selected finite program variant sealed with the source.
    int cauriHouse = 0; // Read only by that variant, including follow-up refusal.
    bool promotionAwardHasText = false;
    bool honoraryAwardHasText = false;
};

enum class PromotionQuestFeedbackKind {
    PROMOTION_QUEST_FEEDBACK_CLASS_SET,
    PROMOTION_QUEST_FEEDBACK_EXPERIENCE,
    PROMOTION_QUEST_FEEDBACK_NEW_AWARD,
    PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT,
    PROMOTION_QUEST_FEEDBACK_QUEST_ADD,
    PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR,
};

/** Ordered semantic presentation requests only. Delivery/ownership fences are a separate live owner. */
struct PromotionQuestFeedback {
    PromotionQuestFeedbackKind kind;
    int step = 0;
    std::string instanceId; // Empty only for the held-cursor request.
    int nativeAward = 0; // Selected-family award for NEW_AWARD, otherwise0.
};

struct PromotionQuestRecipientPatch {
    size_t rosterIndex;
    std::string instanceId;
    std::optional<ClassFormIdentity> identity;
    std::optional<uint64_t> experience;
    std::optional<PromotionQuestAwards> awards;
    std::optional<CharacterInventory> inventory;
};

enum class PromotionQuestOutcome {
    PROMOTION_QUEST_OUTCOME_COMPLETED,
    PROMOTION_QUEST_OUTCOME_MISSING_ITEM,
    PROMOTION_QUEST_OUTCOME_MISSING_AWARD,
};

/**
 * Terminal values only, never live publication authority. before owns the complete read domain for future fences.
 * A throwing preparation exposes no partial result. No Character/Party/provider pointers or rule references escape.
 * Positive replyTextId still needs selected text/resource preflight and copying before a live transaction commits.
 */
struct PromotionQuestStage {
    PromotionQuestScope scope;
    PromotionQuestSnapshot before;
    PromotionQuestOutcome outcome;
    int replyTextId = 0;
    std::vector<PromotionQuestRecipientPatch> recipients;
    std::optional<Item> heldItem;
    std::optional<bool> activeQuest;
    std::optional<bool> completionQuest;
    std::optional<bool> secondaryCompletionQuest;
    std::optional<bool> questBookFlashing;
    std::optional<std::array<int, 3>> npcTopics; // Terminal observed values; live publication writes ONLY initialTopicWrites.
    std::optional<int> cauriHouse; // Only the compiled repaired initial route may publish house0.
    std::vector<PromotionQuestFeedback> feedback;
};

/**
 * Pure compiled Knight, Cleric, Troll, Minotaur, Vampire, Dragon and Dark Elf reward model, not an EVT VM.
 * Requires a reached registered participant policy.
 * Quest-bit initial visibility rechecks its quest bit. Item-based families use authored ordered gates and missing-item replies.
 * Ordered missing item/follow-up award returns a reply-only stage after binding/program/source validation.
 * Evolving comparisons include repeated fix-OFF native storage0; every reached registered identity needs a policy.
 * No live writes, UI/audio, callbacks, RNG, default grants, vitals/learning edits or production class activation.
 */
PromotionQuestStage stagePromotionQuest(const PromotionQuestScope &scope, const PromotionQuestBindingCatalog &bindings,
    const ClassFormCatalog &forms, const EvtProgram &globalProgram, const PromotionQuestSnapshot &snapshot);

} // namespace mm8
