#include "MM8PromotionQuestStage.h"

#include <algorithm>
#include <utility>

#include "Engine/Evt/EvtProgram.h"

#include "Utility/Exception.h"

namespace mm8 {
namespace {

constexpr ItemId questItem = static_cast<ItemId>(539);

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
    requireStage(scope.eventId == 58 || scope.eventId == 735, "audited route");
    requireStage(snapshot.npcTopics[0] == scope.eventId, "current promoter topic");
    const bool initial = scope.eventId == 58;
    if (initial)
        requireStage(snapshot.quest73, "current initial visibility prerequisite");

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
        const bool hasText = promotion ? working.award23HasText : working.award24HasText;
        if (!achieved && hasText)
            feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD, step, row, promotion ? 23 : 24);
        if (!achieved)
            changed[row].awards = true;
        achieved = true;
    };
    auto experience = [&](size_t row, uint64_t amount, int step) {
        auto &recipient = working.recipients[row];
        recipient.experience = std::min<uint64_t>(recipient.experience + amount, UINT64_C(4000000000));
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
            if (current.nativeShadow != 4)
                return false;
            recipient.identity = prepareNativeClassAssignment(forms, current, {5, std::nullopt}).target;
        }
        changed[row].identity = true;
        feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET, step, row);
        return true;
    };
    auto removeOne = [&](int step) {
        // Match the ordinary port's party-wide loop and inventory-before-held priority within the first match.
        for (size_t roster : working.occupiedRosterIds) {
            const size_t row = rowFor(working, roster);
            auto &inventory = working.recipients[row].inventory;
            auto item = inventory.find(questItem);
            if (working.heldItem.itemId != questItem && !item)
                continue;
            if (item) {
                (void)inventory.take(item); // Native vacated-slot reset can throw, but only our copied state changes.
                changed[row].inventory = true;
            } else {
                working.heldItem.Reset(); // Preserve native MAX/backing; no Party/cursor helper or globals.
                heldChanged = true;
                result.feedback.push_back({PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR, step, {}, 0});
            }
            break; // Once exhausted, later cleanup instructions silently do nothing.
        }
    };

    if (initial) {
        const bool hasItem = working.heldItem.itemId == questItem || std::ranges::any_of(working.occupiedRosterIds, [&](size_t roster) {
            return !!working.recipients[rowFor(working, roster)].inventory.find(questItem);
        });
        if (!hasItem) {
            result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM;
            result.replyTextId = globalProgram.instruction(58, 7).data.text_id;
            return result;
        }
        result.replyTextId = globalProgram.instruction(58, working.quest22 ? 12 : 10).data.text_id;
        for (size_t slot = 0; slot < 5; ++slot) {
            const auto selected = fixedRow(working, slot);
            if (!selected)
                continue;
            const int start = 13 + 9 * slot;
            if (promote(*selected, start + 5)) {
                experience(*selected, 50000, start + 6);
                award(*selected, true, start + 7);
                removeOne(start + 8);
            } else {
                experience(*selected, 35000, start + 2);
                award(*selected, false, start + 3);
            }
        }
        result.quest70 = false;
        result.npcTopics = std::array<int, 2>{735, 735};
        // Party-owned subtraction executes once even when fixed slot4 is empty under the default correction.
        const size_t carrier = fixedRow(working, 4).value_or(rowFor(working, working.occupiedRosterIds.front()));
        feedback(PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT, 58, carrier);
    } else {
        const auto &gate = working.recipients[*fixedRow(working, 0)].awards;
        if (!gate.promotion && !gate.honorary) {
            result.outcome = PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_AWARD;
            result.replyTextId = globalProgram.instruction(735, 3).data.text_id;
            return result;
        }
        result.replyTextId = globalProgram.instruction(735, 5).data.text_id;
        for (size_t slot = 1; slot < 5; ++slot) {
            const auto selected = fixedRow(working, slot);
            if (!selected)
                continue;
            const int start = 6 + 6 * (slot - 1);
            const bool promoted = promote(*selected, start + 4);
            award(*selected, promoted, start + (promoted ? 5 : 2));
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
