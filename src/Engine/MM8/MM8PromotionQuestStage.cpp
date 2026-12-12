#include "MM8PromotionQuestStage.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8EventItemRemoval.h"

#include "Utility/Exception.h"

namespace mm8 {
namespace {

void requireStage(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 scoped promotion staging has an invalid {}", field);
}

size_t rowFor(const PromotionQuestSnapshot &snapshot, size_t roster) {
    const auto row = std::ranges::find(snapshot.recipients, roster, &PromotionQuestRecipient::rosterIndex);
    requireStage(row != snapshot.recipients.end(), "retained recipient mapping");
    return row - snapshot.recipients.begin();
}

std::optional<size_t> fixedRow(const PromotionQuestSnapshot &snapshot, size_t slot) {
    if (slot < snapshot.occupiedRosterIds.size())
        return rowFor(snapshot, snapshot.occupiedRosterIds[slot]);
    if (!snapshot.fixEmptyTargets)
        return rowFor(snapshot, 0);
    return std::nullopt;
}

void validateSnapshot(const PromotionQuestSnapshot &snapshot) {
    requireStage(!snapshot.occupiedRosterIds.empty() && snapshot.occupiedRosterIds.size() <= 5 &&
                 snapshot.recipients.size() <= 6, "bounded occupied/native-zero projection");
    requireStage(snapshot.activeIndex >= -1 && (snapshot.activeIndex < 0 ||
                 static_cast<size_t>(snapshot.activeIndex) < snapshot.occupiedRosterIds.size()), "occupied active UI index");
    (void)rowFor(snapshot, 0);
    for (size_t index = 0; index < snapshot.recipients.size(); ++index) {
        const auto &row = snapshot.recipients[index];
        requireStage(!row.instanceId.empty() && (row.rosterIndex == 0 ||
                     std::ranges::find(snapshot.occupiedRosterIds, row.rosterIndex) != snapshot.occupiedRosterIds.end()),
                     "projected stable recipient identity");
        for (size_t prior = 0; prior < index; ++prior)
            requireStage(row.rosterIndex != snapshot.recipients[prior].rosterIndex &&
                         row.instanceId != snapshot.recipients[prior].instanceId, "unique retained recipient");
    }
    for (size_t slot = 0; slot < snapshot.occupiedRosterIds.size(); ++slot) {
        (void)rowFor(snapshot, snapshot.occupiedRosterIds[slot]);
        for (size_t prior = 0; prior < slot; ++prior)
            requireStage(snapshot.occupiedRosterIds[slot] != snapshot.occupiedRosterIds[prior], "unique occupied recipient");
    }
}

struct Changed {
    bool identity = false;
    bool experience = false;
    bool awards = false;
    bool inventory = false;
};

} // namespace

PromotionQuestStage stagePromotionQuest(const PromotionQuestScope &scope, const PromotionQuestBindingCatalog &bindings,
    const ClassFormCatalog &forms, const EvtProgram &globalProgram, const PromotionQuestSnapshot &snapshot) {
    validateSnapshot(snapshot);
    const auto family = promotionQuestFamilyForEvent(scope.eventId);
    requireStage(family.has_value() && snapshot.family == *family, "consistent audited family and reward route");
    const auto &profile = promotionQuestFamilyProfile(*family, &globalProgram);
    requireStage(snapshot.cauriRescueOrder == profile.cauriRescueOrder &&
                 (profile.cauriRescueOrder || snapshot.cauriHouse == 0), "selected Cauri house source domain");
    if (profile.cauriRescueOrder && scope.eventId == profile.initial.eventId)
        requireStage(snapshot.cauriHouse == 304, "rescued Cauri initial house");
    const PromotionQuestTopicAddress current{scope.nativeNpcId, scope.topicSlot};
    const auto observed = std::ranges::find(profile.observedTopics, current);
    requireStage(observed != profile.observedTopics.end() &&
                 static_cast<size_t>(observed - profile.observedTopics.begin()) < profile.observedTopicCount &&
                 snapshot.npcTopics[observed - profile.observedTopics.begin()] == scope.eventId, "current exact promoter topic address");
    if (profile.initialStoryPolicy != PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21)
        requireStage(!snapshot.quest21, "unused quest21 story source");
    if (profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::NONE)
        requireStage(!snapshot.quest22, "unused quest22 story source");
    if (!profile.visibleQuest)
        requireStage(!snapshot.visibleQuest, "item-only visibility source domain");
    if (profile.visibleQuest && profile.activeQuest == profile.visibleQuest)
        requireStage(snapshot.activeQuest == snapshot.visibleQuest, "aliased active/visible quest source");
    if (!profile.completionQuest)
        requireStage(!snapshot.completionQuest && !snapshot.completionQuestHasText,
                     "unused completion quest source domain");
    if (!profile.secondaryCompletionQuest)
        requireStage(!snapshot.secondaryCompletionQuest && !snapshot.secondaryCompletionQuestHasText,
                     "unused secondary completion quest source domain");
    if (!profile.completionQuest && !profile.secondaryCompletionQuest)
        requireStage(!snapshot.questBookFlashing, "unused quest book flashing source domain");
    for (size_t index = profile.observedTopicCount; index < snapshot.npcTopics.size(); ++index)
        requireStage(snapshot.npcTopics[index] == 0, "unused observed topic sentinel");
    const bool initial = scope.eventId == profile.initial.eventId;
    if (initial && profile.visibleQuest)
        requireStage(snapshot.visibleQuest, "current initial visibility prerequisite");

    // Preflight even reply-only paths. The binding lookup checks exact scope and both selected route signatures.
    // Do not require policies for an inactive native0 skipped by the chosen empty-slot policy.
    bool registered = false;
    for (size_t slot = 0; slot < 5; ++slot) {
        const auto selected = fixedRow(snapshot, slot);
        if (!selected)
            continue;
        const auto &identity = snapshot.recipients[*selected].identity;
        (void)forms.resolve(identity.nativeShadow, identity.form);
        if (identity.form) {
            const auto &policy = bindings.resolve(scope, globalProgram, identity);
            if (policy.promotion)
                (void)prepareClassFormPromotion(forms, identity, policy.promotion->target);
            registered = true;
        }
    }
    requireStage(registered, "explicit registered adapter participant");

    PromotionQuestStage result;
    result.scope = scope;
    result.before = snapshot;
    result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED;
    auto working = snapshot; // Only copied quest fields, never a live Character or Party clone.
    std::vector<Changed> changed(working.recipients.size());
    bool heldChanged = false;
    result.feedback.reserve(24);

    auto feedback = [&](PromotionQuestFeedbackKind kind, int step, size_t row, int award = 0) {
        result.feedback.push_back({kind, step, working.recipients[row].instanceId, award});
    };
    auto award = [&](size_t row, bool promotion, int step) {
        auto &recipient = working.recipients[row];
        bool &achieved = promotion ? recipient.awards.promotion : recipient.awards.honorary;
        const bool hasText = promotion ? working.promotionAwardHasText : working.honoraryAwardHasText;
        if (!achieved && hasText)
            feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD, step, row, promotion ? profile.promotionAward : profile.honoraryAward);
        if (!achieved)
            changed[row].awards = true;
        achieved = true;
    };
    auto experience = [&](size_t row, uint64_t amount, int step) {
        auto &recipient = working.recipients[row];
        recipient.experience = std::min<uint64_t>(std::min<uint64_t>(recipient.experience, UINT64_C(4000000000)) + amount, UINT64_C(4000000000));
        changed[row].experience = true;
        feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_EXPERIENCE, step, row);
    };
    auto promote = [&](size_t row, int step) {
        auto &recipient = working.recipients[row];
        const auto current = recipient.identity;
        if (current.form) {
            const auto &policy = bindings.resolve(scope, globalProgram, current);
            if (policy.role == PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY)
                return false;
            requireStage(policy.promotion.has_value(), "prepared exact registered transition");
            recipient.identity = prepareClassFormPromotion(forms, current, policy.promotion->target).target;
        } else {
            if (current.nativeShadow != profile.nativeSourceClass)
                return false;
            recipient.identity = prepareNativeClassAssignment(forms, current, {profile.nativeTargetClass, std::nullopt}).target;
        }
        changed[row].identity = true;
        feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET, step, row);
        return true;
    };
    std::vector<const CharacterInventory *> occupiedInventories;
    occupiedInventories.reserve(working.occupiedRosterIds.size());
    for (size_t roster : working.occupiedRosterIds)
        occupiedInventories.push_back(&working.recipients[rowFor(working, roster)].inventory);
    auto removeOne = [&](int itemId, int step) {
        const auto selected = selectEventItemRemoval(occupiedInventories, working.heldItem.itemId, static_cast<ItemId>(itemId), working.activeIndex);
        if (!selected)
            return; // One initial gate, followed by silently exhausted per-promotion cleanup.
        if (selected->kind == EventItemRemovalKind::HELD) {
            working.heldItem.Reset(); // Only the copied native owner changes; MAX/padding and reset validation remain owned.
            heldChanged = true;
            result.feedback.push_back({PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR, step, {}, 0});
        } else {
            const size_t row = rowFor(working, working.occupiedRosterIds[selected->occupiedSlot]);
            auto &inventory = working.recipients[row].inventory;
            (void)inventory.take(inventory.entry(selected->recordIndex));
            changed[row].inventory = true;
        }
    };

    const auto canPromote = [&](size_t row) {
        const auto &identity = working.recipients[row].identity;
        return identity.form ? bindings.resolve(scope, globalProgram, identity).role == PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE :
            identity.nativeShadow == profile.nativeSourceClass;
    };
    const auto jarPreflight = [&] {
        requireStage(profile.family == PromotionQuestFamily::LICH && profile.recipientItem == 628, "compiled Lich jar policy");
        const auto promotes = [&](size_t slot) {
            const auto row = fixedRow(working, slot);
            return row && canPromote(*row);
        };
        const auto hasJar = [&](size_t slot) {
            const auto row = fixedRow(working, slot);
            return row && (working.heldItem.itemId == static_cast<ItemId>(628) ||
                !!working.recipients[*row].inventory.find(static_cast<ItemId>(628)));
        };
        for (size_t slot = initial ? 0 : 1; slot < 3; ++slot)
            if (promotes(slot) && !hasJar(slot))
                return false;
        // Original successful fourth-member jar branches skip the fifth selector and recheck that same fourth.
        if (promotes(3))
            return hasJar(3);
        if (promotes(4))
            return hasJar(4);
        // Initial's honorary-fifth jump reaches success. Follow-up's corresponding jump reaches the missing reply.
        return initial;
    };

    if (initial) {
        auto hasItem = [&](int itemId) {
            const ItemId wanted = static_cast<ItemId>(itemId);
            return working.heldItem.itemId == wanted || std::ranges::any_of(working.occupiedRosterIds, [&](size_t roster) {
                return !!working.recipients[rowFor(working, roster)].inventory.find(wanted);
            });
        };
        int successReplyStep = profile.initialSuccessReplyStep;
        if (profile.initialItemPolicy == PromotionQuestInitialItemPolicy::DUAL_PRESENCE) {
            requireStage(profile.initialItemGateCount == 2, "finite dual-item presence domain");
            const bool first = hasItem(profile.initialItemGates[0].itemId);
            const bool second = hasItem(profile.initialItemGates[1].itemId);
            const auto presence = first ? (second ? PromotionQuestItemPresence::BOTH : PromotionQuestItemPresence::FIRST_ONLY) :
                (second ? PromotionQuestItemPresence::SECOND_ONLY : PromotionQuestItemPresence::NEITHER);
            const int replyStep = profile.initialItemPresenceReplySteps[std::to_underlying(presence)];
            if (presence != PromotionQuestItemPresence::BOTH) {
                result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM;
                result.replyTextId = globalProgram.instruction(profile.initial.eventId, replyStep).data.text_id;
                return result;
            }
            requireStage(replyStep == successReplyStep, "compiled dual-item success reference");
        } else {
            for (size_t index = 0; index < profile.initialItemGateCount; ++index) {
                const auto &gate = profile.initialItemGates[index];
                if (!hasItem(gate.itemId)) {
                    result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM;
                    result.replyTextId = globalProgram.instruction(profile.initial.eventId, gate.missingReplyStep).data.text_id;
                    return result;
                }
            }
        }
        if (profile.recipientItem && !jarPreflight()) {
            result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM;
            result.replyTextId = globalProgram.instruction(profile.initial.eventId, profile.initialRecipientItemMissingReplyStep).data.text_id;
            return result;
        }
        const bool alternate = (profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::KNIGHT_Q22 && working.quest22) ||
            (profile.initialStoryPolicy == PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21 && working.quest21 && !working.quest22);
        result.replyTextId = globalProgram.instruction(profile.initial.eventId,
            alternate ? profile.initialAlternateReplyStep : successReplyStep).data.text_id;
        bool fifthPromoted = false;
        for (size_t slot = 0; slot < 5; ++slot) {
            const auto selected = fixedRow(working, slot);
            if (!selected)
                continue;
            const int start = profile.initialBlockStart + profile.initialBlockStride * slot;
            if (promote(*selected, start + 5)) {
                fifthPromoted = slot == 4;
                experience(*selected, profile.promotionExperience, start + 6);
                award(*selected, true, start + 7);
                for (size_t index = 0; index < profile.promotionItemRemovalCount; ++index) {
                    const auto &removal = profile.promotionItemRemovals[index];
                    removeOne(removal.itemId, start + removal.instructionOffset);
                }
            } else {
                experience(*selected, profile.honoraryExperience, start + 2);
                award(*selected, false, start + 3);
            }
        }
        // Lich's terminal quest item precedes its quest-subtraction cue. Other families clean up afterward.
        for (size_t index = 0; index < profile.terminalItemRemovalCount; ++index) {
            const auto &removal = profile.terminalItemRemovals[index];
            if (removal.instructionStep < profile.initialQuestSubtractStep)
                removeOne(removal.itemId, removal.instructionStep);
        }
        result.activeQuest = false;
        const size_t first = rowFor(working, working.occupiedRosterIds.front());
        const bool partyCarrier = profile.questSubtractRecipient == PromotionQuestTerminalRecipientPolicy::PARTY_ALWAYS ||
            (profile.questSubtractRecipient == PromotionQuestTerminalRecipientPolicy::PARTY_AFTER_FIFTH_PROMOTION && fifthPromoted);
        const size_t carrier = partyCarrier ? first : fixedRow(working, 4).value_or(first);
        feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT, profile.initialQuestSubtractStep, carrier);
        if (profile.completionQuest) {
            result.completionQuest = true;
            if (!working.completionQuest && working.completionQuestHasText) {
                result.questBookFlashing = true;
                feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD, profile.completionQuestAddStep, carrier);
            }
        }
        if (profile.secondaryCompletionQuest) {
            result.secondaryCompletionQuest = true;
            if (!working.secondaryCompletionQuest && working.secondaryCompletionQuestHasText) {
                result.questBookFlashing = true;
                feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD, profile.secondaryCompletionQuestAddStep, carrier);
            }
        }
        for (size_t index = 0; index < profile.terminalItemRemovalCount; ++index) {
            const auto &removal = profile.terminalItemRemovals[index];
            if (removal.instructionStep > profile.initialQuestSubtractStep)
                removeOne(removal.itemId, removal.instructionStep);
        }
        if (profile.cauriRescueOrder)
            result.cauriHouse = 0;
        result.npcTopics = working.npcTopics;
        for (size_t index = 0; index < profile.initialTopicWriteCount; ++index) {
            const auto &write = profile.initialTopicWrites[index];
            const auto site = std::ranges::find(profile.observedTopics, write.address);
            requireStage(site != profile.observedTopics.end() &&
                         static_cast<size_t>(site - profile.observedTopics.begin()) < profile.observedTopicCount,
                         "observed topic write address");
            (*result.npcTopics)[site - profile.observedTopics.begin()] = write.eventId;
        }
    } else {
        const auto &gate = working.recipients[*fixedRow(working, 0)].awards;
        if (!gate.promotion && !gate.honorary) {
            result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_AWARD;
            const int replyStep = profile.cauriRescueOrder && snapshot.completionQuest ? 35 : profile.followupMissingReplyStep;
            result.replyTextId = globalProgram.instruction(profile.followup.eventId, replyStep).data.text_id;
            return result;
        }
        if (profile.recipientItem && !jarPreflight()) {
            result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM;
            result.replyTextId = globalProgram.instruction(profile.followup.eventId, profile.followupRecipientItemMissingReplyStep).data.text_id;
            return result;
        }
        result.replyTextId = globalProgram.instruction(profile.followup.eventId, profile.followupSuccessReplyStep).data.text_id;
        if (profile.followupQuestSubtractStep >= 0) {
            result.activeQuest = false;
            feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT, profile.followupQuestSubtractStep,
                *fixedRow(working, 0));
        }
        for (size_t slot = 1; slot < 5; ++slot) {
            const auto selected = fixedRow(working, slot);
            if (!selected)
                continue;
            const int start = profile.followupBlockStart + profile.followupBlockStride * (slot - 1);
            const bool promoted = promote(*selected, start + 4);
            award(*selected, promoted, start + (promoted ? 5 : 2));
            if (promoted && profile.recipientItem)
                removeOne(profile.recipientItem, start + 6);
        }
    }

    for (size_t row = 0; row < working.recipients.size(); ++row) {
        const auto flags = changed[row];
        if (!flags.identity && !flags.experience && !flags.awards && !flags.inventory)
            continue;
        auto &recipient = working.recipients[row];
        PromotionQuestRecipientPatch patch{recipient.rosterIndex, recipient.instanceId, {}, {}, {}, {}};
        if (flags.identity)
            patch.identity = std::move(recipient.identity);
        if (flags.experience)
            patch.experience = recipient.experience;
        if (flags.awards)
            patch.awards = recipient.awards;
        if (flags.inventory)
            patch.inventory = std::move(recipient.inventory);
        result.recipients.push_back(std::move(patch));
    }
    if (heldChanged)
        result.heldItem = std::move(working.heldItem);
    return result;
}

} // namespace mm8
