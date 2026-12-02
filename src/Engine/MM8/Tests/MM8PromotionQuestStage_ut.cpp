#include <algorithm>
#include <array>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8PromotionQuestStage.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"

#include "Utility/Exception.h"

#include "MM8PromotionQuestTestData.h"

namespace {

Item ownedQuestItem(int maximum = 19, int padding = 165) {
    Item fields;
    fields.itemId = static_cast<ItemId>(539);
    fields.maxCharges = maximum;
    Item result;
    createMM8GeneratedItem(fields, {fields.itemId, ITEM_TYPE_MISC}, &result); // Synthetic explicit item definition.
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding);
    return result;
}

void addQuestItem(mm8::PromotionQuestRecipient &recipient, int column = 0) {
    const Item item = ownedQuestItem();
    if (!recipient.inventory.tryAdd(Pointi(column, 0), item, {item.itemId, Sizei(1, 1)}))
        throw Exception("Synthetic quest item did not fit its explicit geometry");
}

mm8::PromotionQuestRecipient recipient(size_t roster, mm8::ClassFormIdentity identity) {
    return {roster, "test:instance-" + std::to_string(roster), std::move(identity), 0, {}, {}};
}

mm8::PromotionQuestSnapshot snapshot() {
    mm8::PromotionQuestSnapshot result;
    result.recipients.push_back(recipient(0, {4, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.quest70 = result.quest73 = true;
    result.npcTopics = {58, 58};
    result.award23HasText = result.award24HasText = true;
    addQuestItem(result.recipients[0]);
    return result;
}

const mm8::PromotionQuestRecipientPatch &patchFor(const mm8::PromotionQuestStage &stage, size_t roster) {
    const auto found = std::ranges::find(stage.recipients, roster, &mm8::PromotionQuestRecipientPatch::rosterIndex);
    if (found == stage.recipients.end())
        throw Exception("Missing expected test recipient patch");
    return *found;
}

size_t feedbackCount(const mm8::PromotionQuestStage &stage, mm8::PromotionQuestFeedbackKind kind) {
    return std::ranges::count(stage.feedback, kind, &mm8::PromotionQuestFeedback::kind);
}

} // namespace

UNIT_TEST(MM8PromotionQuestStage, ReorderedFiveMemberPlanKeepsNativeAndExplicitCustomRolesAndCapsXp) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.recipients.push_back(recipient(2, {0, std::nullopt}));
    input.recipients.push_back(recipient(3, honorary)); // Same Knight shadow, explicitly honorary.
    input.recipients.push_back(recipient(4, {2, std::nullopt}));
    input.occupiedRosterIds = {50, 2, 0, 3, 4};
    input.recipients[1].experience = UINT64_C(3999999990);
    const auto stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    EXPECT_EQ(stage.replyTextId, 102);
    EXPECT_EQ(stage.scope, scope());
    EXPECT_EQ(patchFor(stage, 50).identity, target);
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{5, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 0).experience, 50000u);
    for (size_t roster : {2, 3, 4}) {
        EXPECT_FALSE(patchFor(stage, roster).identity);
        EXPECT_EQ(patchFor(stage, roster).experience, 35000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->honorary);
        EXPECT_FALSE(patchFor(stage, roster).awards->promotion);
    }
    ASSERT_TRUE(patchFor(stage, 0).inventory);
    const auto vacant = patchFor(stage, 0).inventory->vacantItem(0);
    ASSERT_TRUE(vacant.mm8RawRecord);
    EXPECT_EQ(vacant.maxCharges, 19);
    EXPECT_EQ(vacant.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 165);
    EXPECT_EQ(stage.quest70, false);
    EXPECT_EQ(stage.npcTopics, (std::array<int, 2>{735, 735}));
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-4"); // Actual fifth slot carries party-owned feedback.
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET), 2u);
    std::vector<int> feedbackSteps;
    for (const auto &effect : stage.feedback)
        feedbackSteps.push_back(effect.step);
    EXPECT_TRUE(std::ranges::is_sorted(feedbackSteps));
    EXPECT_EQ(input.recipients[0].identity.nativeShadow, 4);
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
    EXPECT_EQ(stage.before.recipients[0].inventory.size(), 1);
    EXPECT_EQ(input.recipients[1].experience, UINT64_C(3999999990));
    EXPECT_TRUE(input.quest70);
    EXPECT_EQ(input.npcTopics[0], 58);
}

UNIT_TEST(MM8PromotionQuestStage, LegacyEmptySlotsReadEvolvingInactiveZeroWhileCorrectedPolicySkipsIt) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source; // Inactive storage0 is a registered eligible source.
    input.recipients[1].identity = honorary;
    input.recipients[0].inventory.clear();
    addQuestItem(input.recipients[1]);
    const auto corrected = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(corrected.recipients.size(), 1u);
    EXPECT_EQ(patchFor(corrected, 50).experience, 35000u);
    EXPECT_FALSE(patchFor(corrected, 50).inventory); // Honorary-only blocks do not consume the prerequisite item.
    EXPECT_EQ(feedbackCount(corrected, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET), 0u);
    input.fixEmptyTargets = false;
    const auto legacy = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(legacy, 0).identity, target);
    EXPECT_EQ(patchFor(legacy, 0).experience, 155000u); //50k once, then three evolving honorary35k branches.
    EXPECT_TRUE(patchFor(legacy, 0).awards->promotion);
    EXPECT_TRUE(patchFor(legacy, 0).awards->honorary);
    EXPECT_EQ(feedbackCount(legacy, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLASS_SET), 1u);
    EXPECT_EQ(legacy.feedback.back().instanceId, "test:instance-0");
    // Without an explicit policy for the evolved target, a repeated custom comparison must refuse, not shadow-alias.
    auto incomplete = bindings();
    incomplete[0].participants.pop_back();
    const mm8::PromotionQuestBindingCatalog noTargetPolicy(GameTitle::MM8, classForms, program, incomplete);
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), noTargetPolicy, classForms, program, input), Exception);
    input.recipients[0].identity = {4, std::nullopt};
    const auto nativeZero = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(nativeZero, 0).identity, (mm8::ClassFormIdentity{5, std::nullopt}));
    EXPECT_EQ(patchFor(nativeZero, 0).experience, 155000u);
}

UNIT_TEST(MM8PromotionQuestStage, InventoryBeforeHeldThenLaterInventoryAndExhaustedCleanupKeepNativeOrder) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.recipients.push_back(recipient(1, {4, std::nullopt}));
    input.recipients.push_back(recipient(2, {4, std::nullopt}));
    input.occupiedRosterIds = {0, 50, 1, 2};
    addQuestItem(input.recipients[2]);
    input.heldItem = ownedQuestItem(23, 81);
    const auto stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.recipients.size(), 4u);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0);
    EXPECT_EQ(patchFor(stage, 1).inventory->size(), 0);
    ASSERT_TRUE(stage.heldItem);
    EXPECT_EQ(stage.heldItem->itemId, ITEM_NULL);
    EXPECT_EQ(stage.heldItem->maxCharges, 23);
    EXPECT_EQ(stage.heldItem->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    const auto cursor = std::ranges::find(stage.feedback,
        mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR, &mm8::PromotionQuestFeedback::kind);
    ASSERT_NE(cursor, stage.feedback.end());
    EXPECT_EQ(cursor->step, 30); // First cleanup took first inventory; second took held before later owner's inventory.
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR), 1u);
    for (size_t roster : input.occupiedRosterIds)
        EXPECT_EQ(patchFor(stage, roster).experience, 50000u); // Fourth promotion needs no fourth item.
    input.recipients[0].inventory.clear();
    input.recipients[2].inventory.clear();
    const auto oneHeld = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(oneHeld.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    EXPECT_EQ(oneHeld.recipients.size(), 4u);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(539));
}

UNIT_TEST(MM8PromotionQuestStage, FollowupUsesFirstSlotAwardGateExcludesItsPromotionAndHasNoInitialRewards) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.npcTopics = {735, 735};
    input.quest73 = false; // Follow-up has no initial visibility predicate.
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.promotion = true;
    input.recipients[0].experience = 711;
    const auto stage = mm8::stagePromotionQuest(scope(735), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 202);
    ASSERT_EQ(stage.recipients.size(), 1u);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{5, std::nullopt}));
    EXPECT_FALSE(patchFor(stage, 0).experience);
    EXPECT_FALSE(patchFor(stage, 0).inventory);
    EXPECT_FALSE(stage.quest70);
    EXPECT_FALSE(stage.npcTopics);
    EXPECT_FALSE(stage.heldItem);
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_EXPERIENCE), 0u);
    EXPECT_EQ(stage.before.recipients[0].experience, 711u);
    EXPECT_EQ(stage.before.recipients[0].inventory.size(), 1);
    input.recipients[1].awards = {};
    const auto missing = mm8::stagePromotionQuest(scope(735), catalog, classForms, program, input);
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_AWARD);
    EXPECT_EQ(missing.replyTextId, 201);
    EXPECT_TRUE(missing.recipients.empty());
    EXPECT_TRUE(missing.feedback.empty());
}

UNIT_TEST(MM8PromotionQuestStage, LastNativeResetFailureAndChangedDirectEdgeExposeNoPartialPlanOrInputMutation) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.recipients = {recipient(0, {4, std::nullopt}), recipient(1, {4, std::nullopt}), recipient(2, {4, std::nullopt}),
        recipient(3, {4, std::nullopt}), recipient(50, source)};
    input.occupiedRosterIds = {0, 1, 2, 3, 50};
    for (auto &row : input.recipients)
        addQuestItem(row);
    input.recipients.back().inventory.entry(0)->maxCharges = 256;
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, classForms, program, input), Exception);
    for (const auto &row : input.recipients) {
        EXPECT_EQ(row.experience, 0u);
        EXPECT_FALSE(row.awards.promotion);
        EXPECT_EQ(row.inventory.size(), 1);
    }
    EXPECT_EQ(input.recipients.back().identity, source);
    EXPECT_EQ(input.recipients.back().inventory.entry(0)->maxCharges, 256);
    EXPECT_EQ(input.npcTopics[0], 58);
    input = snapshot();
    input.recipients[0].inventory.clear();
    input.heldItem = ownedQuestItem();
    input.heldItem.maxCharges = 256;
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, classForms, program, input), Exception);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(539));
    EXPECT_EQ(input.recipients[0].experience, 0u);
    input.heldItem = Item(); // Missing prerequisite cannot bypass changed current class-provider edges.
    const auto changedForms = forms(false);
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, changedForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, ReplyOnlyPathsStillRequireCurrentShapeVisibilityTopicAndExplicitPolicies) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.recipients[0].inventory.clear();
    const auto missing = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM);
    EXPECT_EQ(missing.replyTextId, 101);
    EXPECT_TRUE(missing.recipients.empty());
    EXPECT_TRUE(missing.feedback.empty());
    EXPECT_FALSE(missing.quest70);
    EXPECT_FALSE(missing.npcTopics);
    for (int failure = 0; failure < 5; ++failure) {
        auto changed = input;
        switch (failure) {
        case 0: changed.quest73 = false; break;
        case 1: changed.npcTopics[0] = 735; break;
        case 2: changed.recipients[1].identity.form->version++; break;
        case 3: changed.occupiedRosterIds[1] = 0; break;
        case 4: changed.recipients[1].identity = {4, std::nullopt}; break; // Native-only stays outside this adapter.
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, classForms, program, changed), Exception);
    }
    auto wrongScript = QuestScripts();
    wrongScript.initial[55].data.variable_descr.value++;
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, classForms, wrongScript.program(), input), Exception);
    auto wrongScope = scope();
    wrongScope.surface = MM8NpcTopicSurface::STREET;
    EXPECT_THROW((void)mm8::stagePromotionQuest(wrongScope, catalog, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, FeedbackDecisionsUsePreAwardBitsAndSelectedTextWhileAllWritesRemainValues) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].inventory.clear();
    input.heldItem = ownedQuestItem();
    input.recipients[1].awards.promotion = true;
    auto stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD), 0u);
    input.recipients[1].awards.promotion = false;
    input.award23HasText = false;
    stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_TRUE(patchFor(stage, 50).awards->promotion);
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD), 0u);
    input.award23HasText = true;
    stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    ASSERT_EQ(stage.feedback.size(), 5u);
    const std::array expectedSteps = {18, 19, 20, 21, 58};
    for (size_t index = 0; index < expectedSteps.size(); ++index)
        EXPECT_EQ(stage.feedback[index].step, expectedSteps[index]);
    EXPECT_EQ(stage.feedback[2].nativeAward, 23);
    EXPECT_EQ(stage.feedback[2].instanceId, "test:instance-50");
    EXPECT_TRUE(stage.feedback[3].instanceId.empty());
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-50");
    EXPECT_FALSE(input.recipients[1].awards.promotion);
    EXPECT_EQ(input.recipients[1].identity, source);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(539));
}
