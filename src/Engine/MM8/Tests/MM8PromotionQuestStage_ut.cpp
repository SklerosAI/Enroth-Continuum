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

Item ownedQuestItem(int maximum = 19, int padding = 165, ItemId itemId = static_cast<ItemId>(539)) {
    Item fields;
    fields.itemId = itemId;
    fields.maxCharges = maximum;
    Item result;
    createMM8GeneratedItem(fields, {fields.itemId, ITEM_TYPE_MISC}, &result); // Synthetic explicit item definition.
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding);
    return result;
}

void addQuestItem(mm8::PromotionQuestRecipient &recipient, int column = 0, ItemId itemId = static_cast<ItemId>(539)) {
    const Item item = ownedQuestItem(19, 165, itemId);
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
    result.activeQuest = result.visibleQuest = true;
    result.npcTopics = {58, 58};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    addQuestItem(result.recipients[0]);
    return result;
}

mm8::PromotionQuestSnapshot clericSnapshot() {
    mm8::PromotionQuestSnapshot result;
    result.family = mm8::PromotionQuestFamily::CLERIC;
    result.recipients.push_back(recipient(0, {2, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.activeQuest = true;
    result.npcTopics = {81, 0};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    addQuestItem(result.recipients[0], 0, static_cast<ItemId>(626));
    return result;
}

mm8::PromotionQuestSnapshot trollSnapshot() {
    mm8::PromotionQuestSnapshot result;
    result.family = mm8::PromotionQuestFamily::TROLL;
    result.recipients.push_back(recipient(0, {6, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.activeQuest = result.visibleQuest = true;
    result.npcTopics = {36, 734};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    return result;
}

mm8::PromotionQuestSnapshot minotaurSnapshot() {
    mm8::PromotionQuestSnapshot result;
    result.family = mm8::PromotionQuestFamily::MINOTAUR;
    result.recipients.push_back(recipient(0, {8, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.activeQuest = true;
    result.npcTopics = {71, 0};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    addQuestItem(result.recipients[0], 0, static_cast<ItemId>(541));
    addQuestItem(result.recipients[0], 1, static_cast<ItemId>(732));
    return result;
}

mm8::PromotionQuestSnapshot vampireSnapshot() {
    mm8::PromotionQuestSnapshot result;
    result.family = mm8::PromotionQuestFamily::VAMPIRE;
    result.recipients.push_back(recipient(0, {12, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.activeQuest = result.visibleQuest = true; // Both projections represent the same physical Q80.
    result.npcTopics = {90, 0};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    return result;
}

mm8::PromotionQuestSnapshot dragonSnapshot() {
    mm8::PromotionQuestSnapshot result;
    result.family = mm8::PromotionQuestFamily::DRAGON;
    result.recipients.push_back(recipient(0, {14, std::nullopt}));
    result.recipients.push_back(recipient(50, source));
    result.occupiedRosterIds = {0, 50};
    result.activeQuest = result.visibleQuest = true;
    result.npcTopics = {62, 62};
    result.promotionAwardHasText = result.honoraryAwardHasText = true;
    addQuestItem(result.recipients[0], 0, static_cast<ItemId>(540));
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
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{735, 735}));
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
    EXPECT_TRUE(input.activeQuest);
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

UNIT_TEST(MM8PromotionQuestStage, HeldBeforeActiveAndOtherInventoriesThenExhaustedCleanupKeepsNativeOrder) {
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
    EXPECT_EQ(cursor->step, 21); // First cleanup takes held before any active/occupied inventory lookup.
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
    input.visibleQuest = false; // Follow-up has no initial visibility predicate.
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.promotion = true;
    input.recipients[0].experience = 711;
    const auto stage = mm8::stagePromotionQuest(scope(735), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 202);
    ASSERT_EQ(stage.recipients.size(), 1u);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{5, std::nullopt}));
    EXPECT_FALSE(patchFor(stage, 0).experience);
    EXPECT_FALSE(patchFor(stage, 0).inventory);
    EXPECT_FALSE(stage.activeQuest);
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
    EXPECT_FALSE(missing.activeQuest);
    EXPECT_FALSE(missing.npcTopics);
    for (int failure = 0; failure < 5; ++failure) {
        auto changed = input;
        switch (failure) {
        case 0: changed.visibleQuest = false; break;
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
    input.promotionAwardHasText = false;
    stage = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_TRUE(patchFor(stage, 50).awards->promotion);
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD), 0u);
    input.promotionAwardHasText = true;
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

UNIT_TEST(MM8PromotionBindings, ExplicitFamiliesOwnCompleteIndependentPairsAndRejectCrossFamilyProgramDrift) {
    const auto &knight = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::KNIGHT);
    const auto &cleric = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::CLERIC);
    EXPECT_EQ(knight.initial.eventId, 58);
    EXPECT_EQ(cleric.initial.eventId, 81);
    EXPECT_EQ(cleric.bootstrapEvent, 78);
    EXPECT_EQ(cleric.observedTopics[0], (mm8::PromotionQuestTopicAddress{72, 2}));
    EXPECT_EQ(cleric.observedTopicCount, 1u);
    EXPECT_EQ(cleric.visibleQuest, 0);
    EXPECT_FALSE(mm8::promotionQuestFamilyForEvent(78)); // Native bootstrap never acquires reward-adapter authority.
    EXPECT_EQ(mm8::promotionQuestFamilyForEvent(737), mm8::PromotionQuestFamily::CLERIC);
    EXPECT_THROW((void)mm8::promotionQuestFamilyProfile(static_cast<mm8::PromotionQuestFamily>(-1)), Exception);
    auto program = QuestScripts().program();
    ClericQuestScripts().appendTo(program);
    auto definitions = bindings();
    auto clericDefinitions = clericBindings();
    clericDefinitions[0].participants[0].role = mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY;
    clericDefinitions[0].participants[0].target.reset();
    definitions.insert(definitions.end(), clericDefinitions.begin(), clericDefinitions.end());
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog both(GameTitle::MM8, classForms, program, definitions);
    EXPECT_TRUE(both.resolve(scope(), program, source).promotion);
    EXPECT_FALSE(both.resolve(clericScope(), program, source).promotion);
    EXPECT_TRUE(both.resolve(clericScope(737), program, source).promotion);
    auto changed = ClericQuestScripts();
    changed.bootstrap[0].data.text_id++;
    auto drift = QuestScripts().program();
    changed.appendTo(drift);
    EXPECT_THROW((void)both.resolve(scope(), drift, source), Exception); // Every admitted family is frozen together.
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, drift, definitions));
    const mm8::PromotionQuestBindingCatalog knightOnly(GameTitle::MM8, classForms, program, bindings());
    EXPECT_NO_THROW((void)knightOnly.resolve(scope(), drift, source)); // An unadmitted family is not a hidden dependency.
    auto partial = std::vector<mm8::PromotionQuestBindingDefinition>{definitions[0], definitions[3]};
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, partial), Exception);
    definitions.pop_back();
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, definitions), Exception);
}

UNIT_TEST(MM8PromotionBindings, ClericSpecificVisibilityBootstrapAndLateRecipientShapeCannotAliasKnight) {
    const auto classForms = forms();
    const auto definitions = clericBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, ClericQuestScripts().program(), definitions);
    for (int failure = 0; failure < 7; ++failure) {
        auto script = ClericQuestScripts();
        switch (failure) {
        case 0: script.initial[4].opcode = EVENT_EndCanShowDialogItem; break; // Knight has this success-side terminator.
        case 1: script.initial[0].data.variable_descr = {VAR_QBits_QuestsDone, 78}; break;
        case 2: script.initial[51].data.variable_descr.value = 50000; break; // Last promoted XP is35000, not Knight50000.
        case 3: script.initial[55].data.npc_topic_descr.npc_id = 19; break;
        case 4: script.bootstrap[1].data.variable_descr.value = 73; break;
        case 5: script.followup[6].who = CHOOSE_PLAYER1; break;
        case 6: script.followup[29].data.variable_descr.value = 23; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(clericScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
    auto extraExit = ClericQuestScripts().program();
    EvtInstruction exit(EVENT_Exit);
    exit.gameTitle = GameTitle::MM8;
    exit.step = 3;
    extraExit.add(78, exit);
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, extraExit, definitions), Exception);
    auto mixedScope = definitions;
    mixedScope[0].scope.eventId = 58;
    auto all = QuestScripts().program();
    ClericQuestScripts().appendTo(all);
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, all, mixedScope), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, ClericFiveMembersUseExactRewardsOneGateAndOnlyItsOwnQuestAndTopic) {
    const auto program = ClericQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, clericBindings());
    auto input = clericSnapshot();
    input.recipients.push_back(recipient(2, {4, std::nullopt})); // Native Knight is honorary for the Cleric route.
    input.recipients.push_back(recipient(3, honorary));
    input.recipients.push_back(recipient(4, {2, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50}; // Registered eligible fifth recipient.
    input.activeIndex = 1;
    input.heldItem = ownedQuestItem(23, 81, static_cast<ItemId>(626));
    input.recipients[1].experience = UINT64_C(3999999990);
    const auto stage = mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    EXPECT_EQ(stage.replyTextId, 303);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{3, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 4).identity, (mm8::ClassFormIdentity{3, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 50).identity, target);
    EXPECT_EQ(patchFor(stage, 0).experience, 35000u);
    EXPECT_EQ(patchFor(stage, 4).experience, 35000u);
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    for (size_t roster : {2, 3}) {
        EXPECT_FALSE(patchFor(stage, roster).identity);
        EXPECT_EQ(patchFor(stage, roster).experience, 25000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->honorary);
    }
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{737, 0}));
    ASSERT_TRUE(stage.heldItem);
    EXPECT_EQ(stage.heldItem->itemId, ITEM_NULL);
    EXPECT_EQ(stage.heldItem->maxCharges, 23);
    EXPECT_EQ(stage.heldItem->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    ASSERT_TRUE(patchFor(stage, 0).inventory);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0);
    const auto cursor = std::ranges::find(stage.feedback,
        mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR, &mm8::PromotionQuestFeedback::kind);
    ASSERT_NE(cursor, stage.feedback.end());
    EXPECT_EQ(cursor->step, 26); // Native slot1 promotion is first: held wins before the active inventory.
    for (const auto &effect : stage.feedback)
        if (effect.kind == mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD)
            EXPECT_TRUE(effect.nativeAward == 30 || effect.nativeAward == 31);
    EXPECT_EQ(stage.feedback.back().step, 54);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-50");
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(626));
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
    EXPECT_TRUE(input.activeQuest);
}

UNIT_TEST(MM8PromotionQuestStage, ClericReplyOnlyPathsKeepItemVisibilitySeparateAndFollowupExcludesFirstSlot) {
    const auto program = ClericQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, clericBindings());
    auto input = clericSnapshot();
    input.recipients[0].inventory.clear();
    const auto missing = mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input);
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM);
    EXPECT_EQ(missing.replyTextId, 302);
    EXPECT_TRUE(missing.recipients.empty());
    EXPECT_TRUE(missing.feedback.empty());
    EXPECT_FALSE(missing.activeQuest);
    input = clericSnapshot();
    input.activeQuest = false; // Neither the item-visible initial route nor its execution invents a Q78 prerequisite.
    EXPECT_EQ(mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input).outcome,
              mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    input.npcTopics[0] = 737;
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.honorary = true; // Award31 alone satisfies slot0's gate.
    const auto followup = mm8::stagePromotionQuest(clericScope(737), catalog, classForms, program, input);
    EXPECT_EQ(followup.replyTextId, 305);
    ASSERT_EQ(followup.recipients.size(), 1u);
    EXPECT_EQ(patchFor(followup, 0).identity, (mm8::ClassFormIdentity{3, std::nullopt}));
    EXPECT_FALSE(patchFor(followup, 0).experience);
    EXPECT_FALSE(patchFor(followup, 0).inventory);
    EXPECT_FALSE(followup.heldItem);
    EXPECT_FALSE(followup.activeQuest);
    EXPECT_FALSE(followup.npcTopics);
    EXPECT_EQ(input.recipients[1].identity, source); // Eligible first slot is intentionally not promoted.
    input.recipients[1].awards = {};
    EXPECT_EQ(mm8::stagePromotionQuest(clericScope(737), catalog, classForms, program, input).replyTextId, 304);
    input.npcTopics[0] = 81;
    for (int failure = 0; failure < 4; ++failure) {
        auto bad = input;
        switch (failure) {
        case 0: bad.family = mm8::PromotionQuestFamily::KNIGHT; break;
        case 1: bad.quest22 = true; break;
        case 2: bad.visibleQuest = true; break;
        case 3: bad.npcTopics[1] = 737; break;
        }
        EXPECT_THROW((void)mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, bad), Exception);
    }
    input.recipients[0].inventory.clear();
    auto drift = ClericQuestScripts();
    drift.bootstrap[2].data.npc_topic_descr.event_id = 737;
    EXPECT_THROW((void)mm8::stagePromotionQuest(clericScope(), catalog, classForms, drift.program(), input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, SharedRemovalSelectsHeldThenActiveGridAndExplicitNoActiveSafeOrder) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, bindings());
    auto input = snapshot();
    input.recipients[0].identity = {0, std::nullopt}; // Only the registered second member promotes and removes once.
    input.activeIndex = 1;
    addQuestItem(input.recipients[1], 8);
    addQuestItem(input.recipients[1], 1); // Record1 is earlier on the grid than record0.
    const auto active = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_FALSE(patchFor(active, 0).inventory);
    ASSERT_TRUE(patchFor(active, 50).inventory);
    EXPECT_TRUE(patchFor(active, 50).inventory->entry(0));
    EXPECT_FALSE(patchFor(active, 50).inventory->entry(1));
    input.heldItem = ownedQuestItem();
    const auto held = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    EXPECT_FALSE(patchFor(held, 0).inventory);
    EXPECT_FALSE(patchFor(held, 50).inventory);
    ASSERT_TRUE(held.heldItem);
    input.heldItem = Item();
    input.activeIndex = -1;
    const auto noActive = mm8::stagePromotionQuest(scope(), catalog, classForms, program, input);
    ASSERT_TRUE(patchFor(noActive, 0).inventory);
    EXPECT_FALSE(patchFor(noActive, 50).inventory);
    input.activeIndex = 2;
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), catalog, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, ClericFixedEmptyCompatibilityReadsEvolvingInactiveZeroWithoutConsumingItsInventory) {
    const auto program = ClericQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, clericBindings());
    auto input = clericSnapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source;
    input.recipients[1].identity = honorary;
    const auto missing = mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input);
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM);
    addQuestItem(input.recipients[1], 0, static_cast<ItemId>(626));
    const auto corrected = mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input);
    EXPECT_EQ(corrected.recipients.size(), 1u);
    EXPECT_EQ(patchFor(corrected, 50).experience, 25000u);
    input.fixEmptyTargets = false;
    const auto legacy = mm8::stagePromotionQuest(clericScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(legacy, 0).identity, target);
    EXPECT_EQ(patchFor(legacy, 0).experience, 110000u); //35k promotion, then three evolving honorary25k blocks.
    EXPECT_TRUE(patchFor(legacy, 0).awards->promotion);
    EXPECT_TRUE(patchFor(legacy, 0).awards->honorary);
    EXPECT_FALSE(patchFor(legacy, 0).inventory); // Inactive0's item never enters the native party-owned source scan.
    ASSERT_TRUE(patchFor(legacy, 50).inventory);
    EXPECT_EQ(patchFor(legacy, 50).inventory->size(), 0);
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
}

UNIT_TEST(MM8PromotionBindings, TrollRoutesHaveIndependentScopesAndTopicWritesWhileAllThreePairsAreFrozen) {
    const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::TROLL);
    EXPECT_EQ(profile.initial.eventId, 36);
    EXPECT_EQ(profile.initial.sites.front().nativeNpcId, 56);
    EXPECT_EQ(profile.initial.sites.front().topicSlot, 1);
    EXPECT_EQ(profile.initial.sites.front().sourceAuthoredEventId, 36);
    EXPECT_EQ(profile.followup.eventId, 734);
    EXPECT_EQ(profile.followup.sites.front().nativeNpcId, 80);
    EXPECT_EQ(profile.followup.sites.front().topicSlot, 0);
    EXPECT_EQ(profile.followup.sites.front().sourceAuthoredEventId, 734);
    EXPECT_EQ(profile.bootstrapEvent, 0);
    EXPECT_EQ(profile.observedTopicCount, 2u);
    EXPECT_EQ(profile.initialTopicWriteCount, 1u);
    EXPECT_EQ(profile.observedTopics[1], (mm8::PromotionQuestTopicAddress{80, 0}));
    EXPECT_EQ(profile.initialTopicWrites[0].address, (mm8::PromotionQuestTopicAddress{56, 1}));
    EXPECT_EQ(profile.initialTopicWrites[0].eventId, 612);
    EXPECT_EQ(profile.initialTopicWrites[0].instructionStep, 47);
    EXPECT_EQ(&mm8::promotionQuestRouteProfile(734), &profile.followup);
    EXPECT_FALSE(mm8::promotionQuestFamilyForEvent(35));
    EXPECT_FALSE(mm8::promotionQuestFamilyForEvent(612));
    EXPECT_THROW((void)mm8::promotionQuestRouteProfile(612), Exception);

    const auto classForms = forms();
    auto program = QuestScripts().program();
    ClericQuestScripts().appendTo(program);
    TrollQuestScripts().appendTo(program);
    auto definitions = bindings();
    const auto clericDefinitions = clericBindings();
    const auto trollDefinitions = trollBindings();
    definitions.insert(definitions.end(), clericDefinitions.begin(), clericDefinitions.end());
    definitions.insert(definitions.end(), trollDefinitions.begin(), trollDefinitions.end());
    const mm8::PromotionQuestBindingCatalog all(GameTitle::MM8, classForms, program, definitions);
    for (const auto &address : {scope(), clericScope(), trollScope(), trollScope(734)})
        EXPECT_TRUE(all.resolve(address, program, source).promotion);
    auto changed = TrollQuestScripts();
    changed.initial[5].data.text_id++;
    auto drift = QuestScripts().program();
    ClericQuestScripts().appendTo(drift);
    changed.appendTo(drift);
    EXPECT_THROW((void)all.resolve(scope(), drift, source), Exception); // All admitted families are sealed together.
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, drift, definitions));
    const mm8::PromotionQuestBindingCatalog knightOnly(GameTitle::MM8, classForms, program, bindings());
    EXPECT_NO_THROW((void)knightOnly.resolve(scope(), drift, source));
    const mm8::PromotionQuestBindingCatalog trollOnly(GameTitle::MM8, classForms, TrollQuestScripts().program(), trollDefinitions);
    EXPECT_NO_THROW((void)trollOnly.resolve(trollScope(734), TrollQuestScripts().program(), source)); // No bootstrap35/612 dependency.
    definitions.pop_back();
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, definitions), Exception);
    const std::array partial = {bindings()[0], clericBindings()[1], trollDefinitions[0], trollDefinitions[1]};
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, partial), Exception);
}

UNIT_TEST(MM8PromotionBindings, TrollEightStepShapeRejectsItemBlocksLateChangesAndNpcOrColumnAliases) {
    const auto classForms = forms();
    const auto definitions = trollBindings();
    const auto program = TrollQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, definitions);
    for (int failure = 0; failure < 7; ++failure) {
        auto script = TrollQuestScripts();
        switch (failure) {
        case 0: script.initial[0].data.variable_descr.value = 68; break; // Active quest is not the visibility bit.
        case 1: script.initial[10].target_step = 15; break; // Eight-step block ends at14, not a nine-step item block.
        case 2:
            script.initial[13].opcode = EVENT_Subtract;
            script.initial[13].data.variable_descr = {VAR_PlayerItemInHands, 539};
            break;
        case 3: script.initial[44].data.variable_descr.value = 50000; break; // Last promoted XP remains35000.
        case 4: script.initial[47].data.npc_topic_descr.event_id = 734; break; // Source posttopic is recruit612.
        case 5: script.followup[6].who = CHOOSE_PLAYER1; break;
        case 6: script.followup[29].data.variable_descr.value = 22; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(trollScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
    for (int failure = 0; failure < 4; ++failure) {
        auto bad = definitions;
        switch (failure) {
        case 0: bad[0].scope.nativeNpcId = 80; break;
        case 1: bad[1].scope.nativeNpcId = 56; break;
        case 2: bad[1].scope.topicSlot = 1; break;
        case 3: bad[0].scope.eventId = 612; break;
        }
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, bad), Exception);
        EXPECT_THROW((void)catalog.resolve(bad[failure == 1 || failure == 2 ? 1 : 0].scope, program, source), Exception);
    }
}

UNIT_TEST(MM8PromotionQuestStage, TrollFiveMembersKeepItemsAndIndependentFollowupTopicWhileRewardingExactRoles) {
    const auto program = TrollQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, trollBindings());
    auto input = trollSnapshot();
    input.recipients.push_back(recipient(2, {4, std::nullopt}));
    input.recipients.push_back(recipient(3, honorary));
    input.recipients.push_back(recipient(4, {6, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50};
    input.recipients[1].experience = UINT64_C(3999999990);
    input.heldItem = ownedQuestItem(23, 81);
    addQuestItem(input.recipients[0]);
    const auto stage = mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    EXPECT_EQ(stage.replyTextId, 401);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{7, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 4).identity, (mm8::ClassFormIdentity{7, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 50).identity, target); // Registered shadow4 uses its exact edge, not native Troll6 aliasing.
    EXPECT_EQ(patchFor(stage, 0).experience, 35000u);
    EXPECT_EQ(patchFor(stage, 4).experience, 35000u);
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    for (size_t roster : {2, 3}) {
        EXPECT_FALSE(patchFor(stage, roster).identity);
        EXPECT_EQ(patchFor(stage, roster).experience, 25000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->honorary);
    }
    for (const auto &patch : stage.recipients)
        EXPECT_FALSE(patch.inventory);
    EXPECT_FALSE(stage.heldItem);
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR), 0u);
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{612, 734}));
    EXPECT_EQ(stage.feedback.back().step, 46);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-50");
    for (const auto &effect : stage.feedback)
        if (effect.kind == mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD)
            EXPECT_TRUE(effect.nativeAward == 21 || effect.nativeAward == 22);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(539));
    EXPECT_EQ(input.heldItem.maxCharges, 23);
    EXPECT_EQ(input.heldItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
    EXPECT_EQ(input.npcTopics, (std::array<int, 3>{36, 734}));
    EXPECT_TRUE(input.visibleQuest);
    input.activeQuest = false; // Q68 is cleared, never invented as a completion prerequisite.
    EXPECT_EQ(mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input).replyTextId, 401);
    input.visibleQuest = false;
    EXPECT_THROW((void)mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, TrollFollowupReadsNpc80ColumnZeroAndReorderedGateWithoutXpItemOrTopicWrites) {
    const auto program = TrollQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, trollBindings());
    auto input = trollSnapshot();
    input.npcTopics = {612, 734};
    input.visibleQuest = false; // Follow-up has no Q69 check.
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.honorary = true; // Award22 alone gates; eligible first body remains excluded.
    input.heldItem = ownedQuestItem();
    addQuestItem(input.recipients[0]);
    const auto stage = mm8::stagePromotionQuest(trollScope(734), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 403);
    ASSERT_EQ(stage.recipients.size(), 1u);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{7, std::nullopt}));
    EXPECT_TRUE(patchFor(stage, 0).awards->promotion);
    EXPECT_FALSE(patchFor(stage, 0).experience);
    EXPECT_FALSE(patchFor(stage, 0).inventory);
    EXPECT_FALSE(stage.heldItem);
    EXPECT_FALSE(stage.activeQuest);
    EXPECT_FALSE(stage.npcTopics);
    EXPECT_EQ(input.recipients[1].identity, source);
    input.recipients[1].awards = {};
    const auto missing = mm8::stagePromotionQuest(trollScope(734), catalog, classForms, program, input);
    EXPECT_EQ(missing.replyTextId, 402);
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_AWARD);
    EXPECT_TRUE(missing.recipients.empty());
    EXPECT_TRUE(missing.feedback.empty());
    input.npcTopics = {734, 612}; // The first observed entry cannot stand in for the actual NPC80 column0.
    EXPECT_THROW((void)mm8::stagePromotionQuest(trollScope(734), catalog, classForms, program, input), Exception);
    input.npcTopics = {612, 734};
    auto definitions = trollBindings();
    definitions[1].participants.erase(definitions[1].participants.begin() + 1); // Even a reply-only gate preflights source.
    const mm8::PromotionQuestBindingCatalog unbound(GameTitle::MM8, classForms, program, definitions);
    EXPECT_THROW((void)mm8::stagePromotionQuest(trollScope(734), unbound, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, TrollCompatibilityReadsEvolvingNativeZeroAndLateUnboundFifthExposesNoPlan) {
    const auto program = TrollQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, trollBindings());
    auto input = trollSnapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source;
    input.recipients[1].identity = honorary;
    const auto corrected = mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input);
    ASSERT_EQ(corrected.recipients.size(), 1u);
    EXPECT_EQ(patchFor(corrected, 50).experience, 25000u);
    input.fixEmptyTargets = false;
    const auto legacy = mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(legacy, 0).identity, target);
    EXPECT_EQ(patchFor(legacy, 0).experience, 110000u); //35k then three evolving honorary25k blocks.
    EXPECT_TRUE(patchFor(legacy, 0).awards->promotion);
    EXPECT_TRUE(patchFor(legacy, 0).awards->honorary);
    EXPECT_FALSE(patchFor(legacy, 0).inventory);
    EXPECT_FALSE(legacy.heldItem);
    EXPECT_EQ(legacy.npcTopics, (std::array<int, 3>{612, 734}));
    EXPECT_EQ(input.recipients[0].identity, source);
    EXPECT_EQ(input.recipients[0].experience, 0u);
    input = trollSnapshot();
    input.recipients[1].identity = honorary;
    input.recipients.push_back(recipient(2, {6, std::nullopt}));
    input.recipients.push_back(recipient(3, {6, std::nullopt}));
    input.recipients.push_back(recipient(4, source));
    input.occupiedRosterIds = {0, 2, 3, 50, 4};
    auto definitions = trollBindings();
    definitions[0].participants.erase(definitions[0].participants.begin()); // Only fifth registered source is unbound.
    const mm8::PromotionQuestBindingCatalog unbound(GameTitle::MM8, classForms, program, definitions);
    EXPECT_THROW((void)mm8::stagePromotionQuest(trollScope(), unbound, classForms, program, input), Exception);
    EXPECT_EQ(input.recipients[0].identity, (mm8::ClassFormIdentity{6, std::nullopt}));
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_TRUE(input.activeQuest);
    EXPECT_EQ(input.npcTopics, (std::array<int, 3>{36, 734}));
    input.quest22 = true;
    EXPECT_THROW((void)mm8::stagePromotionQuest(trollScope(), catalog, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionBindings, MinotaurSealsBothGatesCleanupBootstrapAndAsymmetricFifthJumpInCompletePairs) {
    const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::MINOTAUR);
    EXPECT_EQ(profile.initial.sites.front().sourceAuthoredEventId, 69);
    EXPECT_EQ(profile.visibilityItem, 732);
    EXPECT_EQ(profile.initialItemGateCount, 2u);
    EXPECT_EQ(profile.initialItemGates[0].itemId, 541);
    EXPECT_EQ(profile.initialItemGates[1].missingReplyStep, 10);
    EXPECT_EQ(profile.terminalItemRemovalCount, 2u);
    EXPECT_EQ(profile.completionQuest, 87);
    EXPECT_FALSE(mm8::promotionQuestFamilyForEvent(69));
    const auto classForms = forms();
    const auto definitions = minotaurBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, MinotaurQuestScripts().program(), definitions);
    for (int failure = 0; failure < 8; ++failure) {
        auto script = MinotaurQuestScripts();
        switch (failure) {
        case 0: script.initial[6].data.variable_descr.value = 732; break; //541 gate is FIRST, not the visible732.
        case 1: script.initial[57].target_step = 63; break; // Native fifth honorary skips Party63.
        case 2: script.initial[63].who = CHOOSE_PLAYER5; break;
        case 3: script.initial[65].data.variable_descr.value = 76; break;
        case 4: script.initial[67].data.variable_descr.value = 541; break;
        case 5: script.initial[58].data.variable_descr.value = std::to_underlying(CLASS_MM8_PATRIARCH); break;
        case 6: script.bootstrap[2].data.npc_topic_descr.index = 2; break;
        case 7: script.followup[29].data.variable_descr.value = 29; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(minotaurScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
    auto program = QuestScripts().program();
    ClericQuestScripts().appendTo(program);
    TrollQuestScripts().appendTo(program);
    MinotaurQuestScripts().appendTo(program);
    auto allDefinitions = bindings();
    for (const auto &family : {clericBindings(), trollBindings(), minotaurBindings()})
        allDefinitions.insert(allDefinitions.end(), family.begin(), family.end());
    const mm8::PromotionQuestBindingCatalog all(GameTitle::MM8, classForms, program, allDefinitions);
    EXPECT_TRUE(all.resolve(minotaurScope(740), program, source).promotion);
    auto changed = MinotaurQuestScripts();
    changed.bootstrap[0].data.text_id++;
    auto drift = QuestScripts().program();
    ClericQuestScripts().appendTo(drift);
    TrollQuestScripts().appendTo(drift);
    changed.appendTo(drift);
    EXPECT_THROW((void)all.resolve(trollScope(), drift, source), Exception);
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, drift, allDefinitions));
    allDefinitions.pop_back();
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, allDefinitions), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurChecksOrderedExecutionGatesWithoutRequiringVisibleItemOrActiveQuest) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.recipients[0].inventory.clear();
    auto missing = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(missing.replyTextId, 502); // Both absent still chooses FIRST541 reply.
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(732));
    EXPECT_EQ(mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input).replyTextId, 502);
    input.recipients[0].inventory.clear();
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(541));
    missing = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(missing.replyTextId, 503); // Late loss of visible732 reaches its authored reply, not a preflight denial.
    EXPECT_EQ(missing.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM);
    EXPECT_TRUE(missing.recipients.empty());
    EXPECT_TRUE(missing.feedback.empty());
    EXPECT_FALSE(missing.completionQuest);
    EXPECT_FALSE(missing.questBookFlashing);
    input.heldItem = ownedQuestItem(23, 81, static_cast<ItemId>(732));
    input.activeQuest = false; // Q76 is cleared, not independently required for success.
    EXPECT_EQ(mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input).replyTextId, 504);
    input.heldItem = Item();
    auto definitions = minotaurBindings();
    definitions[0].participants.erase(definitions[0].participants.begin());
    const mm8::PromotionQuestBindingCatalog unbound(GameTitle::MM8, classForms, program, definitions);
    EXPECT_THROW((void)mm8::stagePromotionQuest(minotaurScope(), unbound, classForms, program, input), Exception);
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurFivePromotionsConsumeSixPairsAndKeepExactNativeAndRegisteredRewards) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.recipients.push_back(recipient(2, {8, std::nullopt}));
    input.recipients.push_back(recipient(3, {8, std::nullopt}));
    input.recipients.push_back(recipient(4, {8, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50};
    input.recipients[1].experience = UINT64_C(3999999990);
    for (int pair = 1; pair < 6; ++pair) {
        addQuestItem(input.recipients[0], pair * 2, static_cast<ItemId>(541));
        addQuestItem(input.recipients[0], pair * 2 + 1, static_cast<ItemId>(732));
    }
    const auto stage = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 504);
    EXPECT_EQ(stage.recipients.size(), 5u);
    for (size_t roster : {0, 2, 3, 4}) {
        EXPECT_EQ(patchFor(stage, roster).identity, (mm8::ClassFormIdentity{9, std::nullopt}));
        EXPECT_EQ(patchFor(stage, roster).experience, 35000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->promotion);
    }
    EXPECT_EQ(patchFor(stage, 50).identity, target); // Exact registered4→7 edge, not native8→9 or a shadow alias.
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    ASSERT_TRUE(patchFor(stage, 0).inventory);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0); // Five per-promotion pairs AND one extra terminal pair.
    EXPECT_EQ(input.recipients[0].inventory.size(), 12);
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_EQ(stage.completionQuest, true);
    EXPECT_FALSE(stage.questBookFlashing); // Selected native completion text is empty in the ordinary route.
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{740, 0}));
    EXPECT_EQ(stage.feedback.back().step, 64);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-2"); // Fifth promotion reaches Party63.
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD), 0u);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurAllHonoraryStillConsumesTerminalPairAndLaterShortagesNeverRevokePromotion) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.recipients[0].identity = {4, std::nullopt};
    input.recipients[1].identity = honorary;
    input.recipients[0].inventory.clear();
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(732));
    input.heldItem = ownedQuestItem(23, 81, static_cast<ItemId>(541));
    const auto honoraryStage = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    for (size_t roster : {0, 50}) {
        EXPECT_FALSE(patchFor(honoraryStage, roster).identity);
        EXPECT_EQ(patchFor(honoraryStage, roster).experience, 25000u);
        EXPECT_TRUE(patchFor(honoraryStage, roster).awards->honorary);
    }
    ASSERT_TRUE(honoraryStage.heldItem);
    EXPECT_EQ(honoraryStage.heldItem->itemId, ITEM_NULL);
    EXPECT_EQ(honoraryStage.heldItem->maxCharges, 23);
    EXPECT_EQ(honoraryStage.heldItem->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    EXPECT_EQ(patchFor(honoraryStage, 0).inventory->size(), 0);
    const auto cursor = std::ranges::find(honoraryStage.feedback,
        mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR, &mm8::PromotionQuestFeedback::kind);
    ASSERT_NE(cursor, honoraryStage.feedback.end());
    EXPECT_EQ(cursor->step, 66); // No per-promotion cleanup when both recipients are honorary.
    EXPECT_EQ(honoraryStage.completionQuest, true);
    input = minotaurSnapshot(); // Only one pair for two promotions plus terminal cleanup; one gate, silent exhaustion.
    const auto exhausted = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(exhausted, 0).identity, (mm8::ClassFormIdentity{9, std::nullopt}));
    EXPECT_EQ(patchFor(exhausted, 50).identity, target);
    EXPECT_EQ(patchFor(exhausted, 50).experience, 35000u);
    EXPECT_EQ(patchFor(exhausted, 0).inventory->size(), 0);
    EXPECT_EQ(exhausted.completionQuest, true);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurCompletionFeedbackUsesNewTextAndExactFifthBranchCarrier) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.recipients.push_back(recipient(2, {4, std::nullopt}));
    input.recipients.push_back(recipient(3, {4, std::nullopt}));
    input.recipients.push_back(recipient(4, {4, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50};
    input.completionQuestHasText = true; // Explicit synthetic metadata; selected native87 has no text.
    for (bool fifthPromotes : {true, false}) {
        input.recipients[1].identity = fifthPromotes ? source : honorary;
        const auto stage = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
        EXPECT_EQ(stage.completionQuest, true);
        EXPECT_EQ(stage.questBookFlashing, true);
        ASSERT_GE(stage.feedback.size(), 2u);
        const auto &sub = stage.feedback[stage.feedback.size() - 2];
        const auto &add = stage.feedback.back();
        EXPECT_EQ(sub.kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT);
        EXPECT_EQ(sub.step, 64);
        EXPECT_EQ(add.kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD);
        EXPECT_EQ(add.step, 65);
        EXPECT_EQ(sub.instanceId, fifthPromotes ? "test:instance-2" : "test:instance-50");
        EXPECT_EQ(add.instanceId, sub.instanceId);
    }
    input.completionQuest = true;
    input.questBookFlashing = true;
    const auto repeated = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(repeated.completionQuest, true);
    EXPECT_FALSE(repeated.questBookFlashing);
    EXPECT_EQ(feedbackCount(repeated, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD), 0u);
    input.completionQuest = false;
    input.completionQuestHasText = false;
    const auto noText = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_FALSE(noText.questBookFlashing); // Preserve an already-flashing book, do not replace it with false.
    EXPECT_EQ(feedbackCount(noText, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD), 0u);
    EXPECT_TRUE(noText.before.questBookFlashing);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurFollowupKeepsCompletionAndItemsWhileCompatibilityReadsEvolvingInactiveZero) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.npcTopics[0] = 740;
    input.completionQuest = input.completionQuestHasText = input.questBookFlashing = true;
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.honorary = true;
    const auto followup = mm8::stagePromotionQuest(minotaurScope(740), catalog, classForms, program, input);
    EXPECT_EQ(followup.replyTextId, 506);
    ASSERT_EQ(followup.recipients.size(), 1u);
    EXPECT_EQ(patchFor(followup, 0).identity, (mm8::ClassFormIdentity{9, std::nullopt}));
    EXPECT_FALSE(patchFor(followup, 0).experience);
    EXPECT_FALSE(patchFor(followup, 0).inventory);
    EXPECT_FALSE(followup.completionQuest);
    EXPECT_FALSE(followup.questBookFlashing);
    EXPECT_FALSE(followup.activeQuest);
    EXPECT_FALSE(followup.npcTopics);
    input.recipients[1].awards = {};
    EXPECT_EQ(mm8::stagePromotionQuest(minotaurScope(740), catalog, classForms, program, input).replyTextId, 505);
    input = minotaurSnapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source;
    input.recipients[1].identity = honorary;
    EXPECT_EQ(mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input).replyTextId, 502);
    addQuestItem(input.recipients[1], 0, static_cast<ItemId>(541));
    addQuestItem(input.recipients[1], 1, static_cast<ItemId>(732));
    const auto corrected = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(corrected.recipients.size(), 1u);
    input.fixEmptyTargets = false;
    input.completionQuestHasText = true;
    const auto legacy = mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(legacy, 0).identity, target);
    EXPECT_EQ(patchFor(legacy, 0).experience, 110000u);
    EXPECT_FALSE(patchFor(legacy, 0).inventory); // Inactive inventory never supplies party gates or removals.
    EXPECT_EQ(patchFor(legacy, 50).inventory->size(), 0);
    EXPECT_EQ(legacy.feedback.back().kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD);
    EXPECT_EQ(legacy.feedback.back().instanceId, "test:instance-0"); // Fifth fallback is now honorary; Party63 was skipped.
    EXPECT_EQ(input.recipients[0].inventory.size(), 2);
}

UNIT_TEST(MM8PromotionQuestStage, MinotaurSecondTerminalResetFailureCannotExposeEarlierRewardsOrHeldReset) {
    const auto program = MinotaurQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, minotaurBindings());
    auto input = minotaurSnapshot();
    input.recipients[0].identity = {4, std::nullopt};
    input.recipients[1].identity = honorary;
    input.recipients[0].inventory.clear();
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(732));
    input.recipients[0].inventory.entry(0)->maxCharges = 256;
    input.heldItem = ownedQuestItem(23, 81, static_cast<ItemId>(541));
    input.completionQuestHasText = true;
    EXPECT_THROW((void)mm8::stagePromotionQuest(minotaurScope(), catalog, classForms, program, input), Exception);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(541));
    EXPECT_EQ(input.heldItem.maxCharges, 23);
    EXPECT_EQ(input.heldItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    EXPECT_EQ(input.recipients[0].inventory.entry(0)->maxCharges, 256);
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_FALSE(input.recipients[0].awards.honorary);
    EXPECT_TRUE(input.activeQuest);
    EXPECT_FALSE(input.completionQuest);
    EXPECT_FALSE(input.questBookFlashing);
    EXPECT_EQ(input.npcTopics[0], 71);
}

UNIT_TEST(MM8PromotionBindings, VampireSealsFiniteRepliesFourStepBootstrapAndAllFiveCompleteFamilyPairs) {
    const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::VAMPIRE);
    EXPECT_EQ(profile.initialItemPolicy, mm8::PromotionQuestInitialItemPolicy::DUAL_PRESENCE);
    EXPECT_EQ(profile.initialItemPresenceReplySteps, (std::array<int, 4>{8, 13, 10, 15}));
    EXPECT_EQ(profile.initialItemGates[0].itemId, 627);
    EXPECT_EQ(profile.initialItemGates[1].itemId, 612);
    EXPECT_EQ(profile.activeQuest, profile.visibleQuest);
    EXPECT_EQ(profile.bootstrapInstructionCount, 4);
    EXPECT_FALSE(mm8::promotionQuestFamilyForEvent(83));
    EXPECT_EQ(mm8::promotionQuestFamilyForEvent(738), mm8::PromotionQuestFamily::LICH); // Adjacent column is a different sealed family.
    const auto classForms = forms();
    const auto definitions = vampireBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, VampireQuestScripts().program(), definitions);
    for (int failure = 0; failure < 7; ++failure) {
        auto script = VampireQuestScripts();
        switch (failure) {
        case 0: script.initial[7].target_step = 13; break; // Missing627 must distinguish612 presence via step10.
        case 1: script.initial[12].data.variable_descr.value = 627; break;
        case 2: script.initial[66].opcode = EVENT_ForPartyMember; script.initial[66].who = CHOOSE_PARTY; break;
        case 3: script.initial[67].who = CHOOSE_PLAYER5; break;
        case 4: script.initial[69].data.variable_descr.value = 627; break;
        case 5: script.bootstrap[3].opcode = EVENT_EndCanShowDialogItem; break;
        case 6: script.followup[29].data.variable_descr.value = 33; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(vampireScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
    auto wrongColumn = definitions;
    wrongColumn[0].scope.topicSlot = 2;
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, VampireQuestScripts().program(), wrongColumn), Exception);
    auto program = QuestScripts().program();
    ClericQuestScripts().appendTo(program);
    TrollQuestScripts().appendTo(program);
    MinotaurQuestScripts().appendTo(program);
    VampireQuestScripts().appendTo(program);
    auto allDefinitions = bindings();
    for (const auto &family : {clericBindings(), trollBindings(), minotaurBindings(), vampireBindings()})
        allDefinitions.insert(allDefinitions.end(), family.begin(), family.end());
    const mm8::PromotionQuestBindingCatalog all(GameTitle::MM8, classForms, program, allDefinitions);
    EXPECT_TRUE(all.resolve(vampireScope(739), program, source).promotion);
    auto changed = VampireQuestScripts();
    changed.bootstrap[0].data.text_id++;
    auto drift = QuestScripts().program();
    ClericQuestScripts().appendTo(drift);
    TrollQuestScripts().appendTo(drift);
    MinotaurQuestScripts().appendTo(drift);
    changed.appendTo(drift);
    EXPECT_THROW((void)all.resolve(minotaurScope(), drift, source), Exception);
    allDefinitions.pop_back();
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, allDefinitions), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, VampireKeepsFourPresenceRepliesDistinctAndRejectsContradictoryQuestAlias) {
    const auto program = VampireQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, vampireBindings());
    for (int presence = 0; presence < 4; ++presence) {
        auto input = vampireSnapshot();
        if (presence & 1)
            addQuestItem(input.recipients[0], 0, static_cast<ItemId>(627));
        if (presence & 2)
            addQuestItem(input.recipients[0], 1, static_cast<ItemId>(612));
        const auto stage = mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input);
        EXPECT_EQ(stage.replyTextId, (std::array{602, 603, 604, 605})[presence]);
        if (presence != 3) {
            EXPECT_EQ(stage.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_ITEM);
            EXPECT_TRUE(stage.recipients.empty());
            EXPECT_TRUE(stage.feedback.empty());
            EXPECT_FALSE(stage.activeQuest);
            EXPECT_FALSE(stage.npcTopics);
        } else {
            EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{13, std::nullopt}));
            EXPECT_EQ(patchFor(stage, 50).identity, target);
            EXPECT_EQ(stage.activeQuest, false); // The live owner projects this one physical Q80 clear to BOTH fields.
            EXPECT_TRUE(stage.before.activeQuest);
            EXPECT_TRUE(stage.before.visibleQuest);
            EXPECT_FALSE(stage.completionQuest);
            EXPECT_FALSE(stage.questBookFlashing);
        }
        EXPECT_EQ(input.recipients[0].experience, 0u);
        EXPECT_TRUE(input.activeQuest);
        EXPECT_TRUE(input.visibleQuest);
    }
    auto inconsistent = vampireSnapshot();
    inconsistent.activeQuest = false;
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, inconsistent), Exception);
    inconsistent.activeQuest = true;
    inconsistent.visibleQuest = false;
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, inconsistent), Exception);
    inconsistent.activeQuest = false;
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, inconsistent), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, VampireFivePromotionsConsumeSixPairsButQuestFeedbackRemainsOnFifthBeforePartyCleanup) {
    const auto program = VampireQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, vampireBindings());
    auto input = vampireSnapshot();
    input.recipients.push_back(recipient(2, {12, std::nullopt}));
    input.recipients.push_back(recipient(3, {12, std::nullopt}));
    input.recipients.push_back(recipient(4, {12, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50};
    input.recipients[1].experience = UINT64_C(3999999990);
    for (int pair = 0; pair < 6; ++pair) {
        addQuestItem(input.recipients[0], pair * 2, static_cast<ItemId>(627));
        addQuestItem(input.recipients[0], pair * 2 + 1, static_cast<ItemId>(612));
    }
    const auto stage = mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 605);
    for (size_t roster : {0, 2, 3, 4}) {
        EXPECT_EQ(patchFor(stage, roster).identity, (mm8::ClassFormIdentity{13, std::nullopt}));
        EXPECT_EQ(patchFor(stage, roster).experience, 35000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->promotion);
    }
    EXPECT_EQ(patchFor(stage, 50).identity, target); // Exact registered4→7 edge, independent from native12→13.
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0);
    EXPECT_EQ(input.recipients[0].inventory.size(), 12);
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{739, 0}));
    EXPECT_EQ(stage.feedback.back().kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT);
    EXPECT_EQ(stage.feedback.back().step, 66);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-50"); // Even a fifth promotion clears BEFORE Party67.
    EXPECT_FALSE(stage.completionQuest);
    EXPECT_FALSE(stage.questBookFlashing);
    for (const auto &effect : stage.feedback)
        if (effect.kind == mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_NEW_AWARD)
            EXPECT_TRUE(effect.nativeAward == 32 || effect.nativeAward == 33);
}

UNIT_TEST(MM8PromotionQuestStage, VampireAllHonoraryTerminalCleanupKeepsRawHeldOwnerAndLateSecondFailureCannotEscape) {
    const auto program = VampireQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, vampireBindings());
    auto input = vampireSnapshot();
    input.recipients[0].identity = {4, std::nullopt};
    input.recipients[1].identity = honorary;
    input.heldItem = ownedQuestItem(23, 81, static_cast<ItemId>(627));
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(612));
    const auto stage = mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input);
    for (size_t roster : {0, 50}) {
        EXPECT_FALSE(patchFor(stage, roster).identity);
        EXPECT_EQ(patchFor(stage, roster).experience, 25000u);
        EXPECT_TRUE(patchFor(stage, roster).awards->honorary);
    }
    ASSERT_TRUE(stage.heldItem);
    EXPECT_EQ(stage.heldItem->itemId, ITEM_NULL);
    EXPECT_EQ(stage.heldItem->maxCharges, 23);
    EXPECT_EQ(stage.heldItem->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0);
    ASSERT_GE(stage.feedback.size(), 2u);
    EXPECT_EQ(stage.feedback[stage.feedback.size() - 2].step, 66);
    EXPECT_EQ(stage.feedback.back().kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR);
    EXPECT_EQ(stage.feedback.back().step, 68);
    input.recipients[0].inventory.entry(0)->maxCharges = 256; // Failure at terminal69 AFTER copied held reset68.
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input), Exception);
    EXPECT_EQ(input.heldItem.itemId, static_cast<ItemId>(627));
    EXPECT_EQ(input.heldItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 81);
    EXPECT_EQ(input.recipients[0].inventory.entry(0)->maxCharges, 256);
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_FALSE(input.recipients[0].awards.honorary);
    EXPECT_TRUE(input.activeQuest);
    EXPECT_TRUE(input.visibleQuest);
    EXPECT_EQ(input.npcTopics[0], 90);
}

UNIT_TEST(MM8PromotionQuestStage, VampireFollowupAllowsClearedAliasAndCompatibilityUsesEvolvingInactiveZeroNotItsItems) {
    const auto program = VampireQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, vampireBindings());
    auto input = vampireSnapshot();
    input.npcTopics[0] = 739;
    input.activeQuest = input.visibleQuest = false;
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.honorary = true;
    const auto followup = mm8::stagePromotionQuest(vampireScope(739), catalog, classForms, program, input);
    EXPECT_EQ(followup.replyTextId, 607);
    ASSERT_EQ(followup.recipients.size(), 1u);
    EXPECT_EQ(patchFor(followup, 0).identity, (mm8::ClassFormIdentity{13, std::nullopt}));
    EXPECT_FALSE(patchFor(followup, 0).experience);
    EXPECT_FALSE(patchFor(followup, 0).inventory);
    EXPECT_FALSE(followup.activeQuest);
    EXPECT_FALSE(followup.npcTopics);
    EXPECT_EQ(input.recipients[1].identity, source);
    input.recipients[1].awards = {};
    EXPECT_EQ(mm8::stagePromotionQuest(vampireScope(739), catalog, classForms, program, input).replyTextId, 606);
    input = vampireSnapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source;
    input.recipients[1].identity = honorary;
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(627));
    addQuestItem(input.recipients[0], 1, static_cast<ItemId>(612));
    EXPECT_EQ(mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input).replyTextId, 602);
    addQuestItem(input.recipients[1], 0, static_cast<ItemId>(627));
    addQuestItem(input.recipients[1], 1, static_cast<ItemId>(612));
    EXPECT_EQ(mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input).recipients.size(), 1u);
    input.fixEmptyTargets = false;
    const auto legacy = mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(legacy, 0).identity, target);
    EXPECT_EQ(patchFor(legacy, 0).experience, 110000u);
    EXPECT_FALSE(patchFor(legacy, 0).inventory);
    EXPECT_EQ(patchFor(legacy, 50).inventory->size(), 0);
    EXPECT_EQ(legacy.feedback.back().step, 66);
    EXPECT_EQ(legacy.feedback.back().instanceId, "test:instance-0");
    EXPECT_EQ(input.recipients[0].inventory.size(), 2);
}

UNIT_TEST(MM8PromotionQuestStage, VampireReplyOnlyThirdBranchStillFencesLateRegisteredPoliciesAndSelectedSignature) {
    const auto program = VampireQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, vampireBindings());
    auto input = vampireSnapshot();
    input.recipients[1].identity = honorary;
    input.recipients.push_back(recipient(2, {12, std::nullopt}));
    input.recipients.push_back(recipient(3, {12, std::nullopt}));
    input.recipients.push_back(recipient(4, source));
    input.occupiedRosterIds = {0, 2, 3, 50, 4};
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(627)); // Only first: third physical reply site13.
    EXPECT_EQ(mm8::stagePromotionQuest(vampireScope(), catalog, classForms, program, input).replyTextId, 603);
    auto definitions = vampireBindings();
    definitions[0].participants.erase(definitions[0].participants.begin());
    const mm8::PromotionQuestBindingCatalog unbound(GameTitle::MM8, classForms, program, definitions);
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), unbound, classForms, program, input), Exception);
    auto changed = VampireQuestScripts();
    changed.initial[13].data.text_id++;
    EXPECT_THROW((void)mm8::stagePromotionQuest(vampireScope(), catalog, classForms, changed.program(), input), Exception);
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, changed.program(), vampireBindings()));
    EXPECT_EQ(input.recipients[0].identity, (mm8::ClassFormIdentity{12, std::nullopt}));
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
    EXPECT_TRUE(input.activeQuest);
    EXPECT_TRUE(input.visibleQuest);
}

UNIT_TEST(MM8PromotionBindings, DragonRequiresEveryExactSiteAndSeparatesOriginalHouseZeroFromCurrentRooms) {
    const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::DRAGON);
    ASSERT_EQ(profile.initial.sites.size(), 3u);
    ASSERT_EQ(profile.followup.sites.size(), 3u);
    EXPECT_EQ(profile.initial.sites[0].sourceAuthoredHouseId, 178);
    EXPECT_EQ(profile.initial.sites[1].sourceAuthoredHouseId, 0);
    EXPECT_EQ(profile.initial.sites[1].npcHouseId, 175);
    EXPECT_EQ(profile.initial.sites[2].npcHouseId, 178);
    EXPECT_EQ(profile.questSubtractRecipient, mm8::PromotionQuestTerminalRecipientPolicy::PARTY_ALWAYS);
    const auto classForms = forms();
    const auto program = DragonQuestScripts().program();
    const auto definitions = dragonBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, definitions);
    for (size_t site = 0; site < 3; ++site)
        for (int event : {62, 736}) {
            const auto current = dragonScope(event, site);
            EXPECT_EQ(&mm8::promotionQuestRouteSite(current), &mm8::promotionQuestRouteProfile(event).sites[site]);
            EXPECT_TRUE(catalog.resolve(current, program, source).promotion);
        }
    for (size_t removed = 0; removed < definitions.size(); ++removed) {
        auto partial = definitions;
        partial.erase(partial.begin() + removed);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, partial), Exception);
    }
    const std::array mainOnly = {definitions[0], definitions[1]};
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, mainOnly), Exception);
    for (int failure = 0; failure < 5; ++failure) {
        auto bad = dragonScope(62, 1);
        switch (failure) {
        case 0: bad.npcHouseId = 0; break; // Original house0 never grants current house0 authority.
        case 1: bad.surface = MM8NpcTopicSurface::STREET; bad.surfaceHouseId = 0; break;
        case 2: bad.loadedMapId = 28; bad.mapFilename = "d17.blv"; break; // Correct NPC66, wrong room/map combination.
        case 3: bad.topicSlot = 1; break;
        case 4: bad.nativeNpcId = 21; break;
        }
        EXPECT_THROW((void)mm8::promotionQuestRouteSite(bad), Exception);
        EXPECT_THROW((void)catalog.resolve(bad, program, source), Exception);
    }
    const mm8::PromotionQuestRouteSite *retained = nullptr;
    {
        const auto ephemeralScope = dragonScope(736, 2);
        retained = &mm8::promotionQuestRouteSite(ephemeralScope);
    }
    EXPECT_EQ(retained->nativeNpcId, 66); // Definition lookup returns static metadata, not caller scope storage.
    EXPECT_EQ(retained->sourceAuthoredHouseId, 0);
}

UNIT_TEST(MM8PromotionBindings, DragonExactGrammarAndSixteenKnownSitesKeepAllAdmittedProgramsFrozen) {
    const auto classForms = forms();
    const auto definitions = dragonBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, DragonQuestScripts().program(), definitions);
    for (int failure = 0; failure < 7; ++failure) {
        auto script = DragonQuestScripts();
        switch (failure) {
        case 0: script.initial[9].target_step = 13; break; // Q22 overrides Q21, not an independent alternate.
        case 1: script.initial[10].data.variable_descr.value = 22; break;
        case 2: script.initial[55].target_step = 61; break; // Last honorary must reach Party60.
        case 3: script.initial[60].who = CHOOSE_PLAYER5; break;
        case 4: script.initial[57].data.variable_descr.value = 50000; break;
        case 5: script.initial[63].data.npc_topic_descr.npc_id = 21; break;
        case 6: script.followup[29].data.variable_descr.value = 27; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(dragonScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
    auto program = QuestScripts().program();
    ClericQuestScripts().appendTo(program);
    TrollQuestScripts().appendTo(program);
    MinotaurQuestScripts().appendTo(program);
    VampireQuestScripts().appendTo(program);
    DragonQuestScripts().appendTo(program);
    auto allDefinitions = bindings();
    for (const auto &family : {clericBindings(), trollBindings(), minotaurBindings(), vampireBindings(), dragonBindings()})
        allDefinitions.insert(allDefinitions.end(), family.begin(), family.end());
    ASSERT_EQ(allDefinitions.size(), 16u);
    const mm8::PromotionQuestBindingCatalog all(GameTitle::MM8, classForms, program, allDefinitions);
    auto changed = DragonQuestScripts();
    changed.initial[13].data.text_id++;
    auto drift = QuestScripts().program();
    ClericQuestScripts().appendTo(drift);
    TrollQuestScripts().appendTo(drift);
    MinotaurQuestScripts().appendTo(drift);
    VampireQuestScripts().appendTo(drift);
    changed.appendTo(drift);
    EXPECT_THROW((void)all.resolve(vampireScope(), drift, source), Exception);
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, drift, allDefinitions));
    allDefinitions.push_back(definitions.front());
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, allDefinitions), Exception);
    EvtInstruction unrelated(EVENT_Exit);
    unrelated.gameTitle = GameTitle::MM8;
    unrelated.step = 0;
    program.add(60, unrelated); // Offer60 is not a bootstrap into the already-authored reward column2.
    EXPECT_NO_THROW((void)catalog.resolve(dragonScope(), program, source));
}

UNIT_TEST(MM8PromotionQuestStage, DragonFiniteStoryRepliesWorkAtEverySiteWithoutChangingTheCurrentScene) {
    const auto program = DragonQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, dragonBindings());
    for (size_t site = 0; site < 3; ++site)
        for (int flags = 0; flags < 4; ++flags) {
            auto input = dragonSnapshot();
            input.quest21 = flags & 1;
            input.quest22 = flags & 2;
            const auto current = dragonScope(62, site);
            const auto stage = mm8::stagePromotionQuest(current, catalog, classForms, program, input);
            EXPECT_EQ(stage.replyTextId, input.quest21 && !input.quest22 ? 703 : 702);
            EXPECT_EQ(stage.scope, current); // No native relocation is part of this detached reward plan.
            EXPECT_EQ(stage.before.quest21, input.quest21);
            EXPECT_EQ(stage.before.quest22, input.quest22);
            EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{736, 736}));
            EXPECT_EQ(stage.activeQuest, false);
            EXPECT_TRUE(stage.before.visibleQuest); // Q75 stays separate from the cleared active Q74.
        }
    auto missing = dragonSnapshot();
    missing.recipients[0].inventory.clear();
    missing.quest21 = missing.quest22 = true;
    EXPECT_EQ(mm8::stagePromotionQuest(dragonScope(), catalog, classForms, program, missing).replyTextId, 701);
    auto legacy = snapshot();
    legacy.quest21 = true;
    const auto knightProgram = QuestScripts().program();
    const mm8::PromotionQuestBindingCatalog knight(GameTitle::MM8, classForms, knightProgram, bindings());
    EXPECT_THROW((void)mm8::stagePromotionQuest(scope(), knight, classForms, knightProgram, legacy), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, DragonMixedFiveMembersRemoveOnlyPerPromotionAndAlwaysUsePartyQuestCarrier) {
    const auto program = DragonQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, dragonBindings());
    auto input = dragonSnapshot();
    input.recipients.push_back(recipient(2, {4, std::nullopt}));
    input.recipients.push_back(recipient(3, honorary));
    input.recipients.push_back(recipient(4, {14, std::nullopt}));
    input.occupiedRosterIds = {2, 0, 3, 4, 50};
    input.recipients[1].experience = UINT64_C(3999999990);
    for (int column = 1; column < 4; ++column)
        addQuestItem(input.recipients[0], column, static_cast<ItemId>(540));
    const auto stage = mm8::stagePromotionQuest(dragonScope(62, 2), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{15, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 4).identity, (mm8::ClassFormIdentity{15, std::nullopt}));
    EXPECT_EQ(patchFor(stage, 50).identity, target);
    EXPECT_EQ(patchFor(stage, 0).experience, 35000u);
    EXPECT_EQ(patchFor(stage, 50).experience, UINT64_C(4000000000));
    EXPECT_EQ(patchFor(stage, 2).experience, 25000u);
    EXPECT_EQ(patchFor(stage, 3).experience, 25000u);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 1); // Three promotions; NO extra terminal540 subtraction.
    EXPECT_EQ(stage.feedback.back().step, 61);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-2");
    EXPECT_FALSE(stage.completionQuest);
    EXPECT_FALSE(stage.questBookFlashing);
    input.recipients[1].identity = honorary; // Fifth honorary still jumps60Party, unlike Minotaur's bypass.
    const auto fifthHonorary = mm8::stagePromotionQuest(dragonScope(62, 1), catalog, classForms, program, input);
    EXPECT_FALSE(patchFor(fifthHonorary, 50).identity);
    EXPECT_EQ(patchFor(fifthHonorary, 0).inventory->size(), 2);
    EXPECT_EQ(fifthHonorary.feedback.back().instanceId, "test:instance-2");
    EXPECT_EQ(input.recipients[0].inventory.size(), 4);
}

UNIT_TEST(MM8PromotionQuestStage, DragonFollowupReordersExclusionAcrossAllSitesAndLegacyPartyCarrierStaysOccupied) {
    const auto program = DragonQuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, dragonBindings());
    auto input = dragonSnapshot();
    input.npcTopics = {736, 736};
    input.activeQuest = input.visibleQuest = false;
    input.quest21 = input.quest22 = true;
    input.occupiedRosterIds = {50, 0};
    input.recipients[1].awards.honorary = true;
    for (size_t site = 0; site < 3; ++site) {
        const auto followup = mm8::stagePromotionQuest(dragonScope(736, site), catalog, classForms, program, input);
        EXPECT_EQ(followup.replyTextId, 705);
        ASSERT_EQ(followup.recipients.size(), 1u);
        EXPECT_EQ(patchFor(followup, 0).identity, (mm8::ClassFormIdentity{15, std::nullopt}));
        EXPECT_FALSE(patchFor(followup, 0).experience);
        EXPECT_FALSE(patchFor(followup, 0).inventory);
        EXPECT_FALSE(followup.activeQuest);
        EXPECT_FALSE(followup.npcTopics);
    }
    input.recipients[1].awards = {};
    EXPECT_EQ(mm8::stagePromotionQuest(dragonScope(736, 1), catalog, classForms, program, input).replyTextId, 704);
    input = dragonSnapshot();
    input.occupiedRosterIds = {50};
    input.recipients[0].identity = source;
    input.recipients[1].identity = honorary;
    EXPECT_EQ(mm8::stagePromotionQuest(dragonScope(), catalog, classForms, program, input).replyTextId, 701);
    addQuestItem(input.recipients[1], 0, static_cast<ItemId>(540));
    const auto corrected = mm8::stagePromotionQuest(dragonScope(), catalog, classForms, program, input);
    EXPECT_EQ(corrected.recipients.size(), 1u);
    EXPECT_FALSE(patchFor(corrected, 50).inventory); // All honorary, no terminal cleanup.
    input.fixEmptyTargets = false;
    const auto compatibility = mm8::stagePromotionQuest(dragonScope(), catalog, classForms, program, input);
    EXPECT_EQ(patchFor(compatibility, 0).identity, target);
    EXPECT_EQ(patchFor(compatibility, 0).experience, 110000u);
    EXPECT_FALSE(patchFor(compatibility, 0).inventory);
    EXPECT_EQ(patchFor(compatibility, 50).inventory->size(), 0);
    EXPECT_EQ(compatibility.feedback.back().instanceId, "test:instance-50"); // Party60, never inactive0's portrait.
    EXPECT_EQ(input.recipients[0].inventory.size(), 1);
}

UNIT_TEST(MM8PromotionQuestStage, DragonReplyOnlyLatePolicyCannotInheritFromAnotherCompiledSite) {
    const auto program = DragonQuestScripts().program();
    const auto classForms = forms();
    auto definitions = dragonBindings();
    definitions[4].participants.erase(definitions[4].participants.begin()); // NPC66/H178 initial source is unbound here only.
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, definitions);
    auto input = dragonSnapshot();
    input.recipients[0].inventory.clear();
    input.recipients[1].identity = honorary;
    input.recipients.push_back(recipient(2, {14, std::nullopt}));
    input.recipients.push_back(recipient(3, {14, std::nullopt}));
    input.recipients.push_back(recipient(4, source));
    input.occupiedRosterIds = {0, 2, 3, 50, 4};
    EXPECT_EQ(mm8::stagePromotionQuest(dragonScope(62, 0), catalog, classForms, program, input).replyTextId, 701);
    EXPECT_THROW((void)mm8::stagePromotionQuest(dragonScope(62, 2), catalog, classForms, program, input), Exception);
    EXPECT_EQ(input.recipients[0].experience, 0u);
    EXPECT_EQ(input.recipients[0].identity, (mm8::ClassFormIdentity{14, std::nullopt}));
    EXPECT_EQ(input.npcTopics, (std::array<int, 3>{62, 62}));
    EXPECT_TRUE(input.activeQuest);
}

UNIT_TEST(MM8PromotionBindings, DarkElfRequiresTheRescuedStreetSubjectAndDistinctHouseFollowup) {
    const auto classForms = forms();
    const auto program = DarkElfQuestScripts().program();
    const auto definitions = darkElfBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, definitions);
    for (int event : {25, 733})
        EXPECT_EQ(catalog.resolve(darkElfScope(event), program, source).promotion->target, target);
    for (size_t omitted = 0; omitted < 2; ++omitted) {
        auto partial = definitions;
        partial.erase(partial.begin() + omitted);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, partial), Exception);
    }
    for (int fault = 0; fault < 6; ++fault) {
        auto wrong = darkElfScope();
        switch (fault) {
        case 0: wrong.surface = MM8NpcTopicSurface::HOUSE; break;
        case 1: wrong.surfaceHouseId = 390; break;
        case 2: wrong.npcHouseId = 390; break;
        case 3: wrong.nativeNpcId = 52; break;
        case 4: wrong.loadedMapId = 3; wrong.mapFilename = "out03.odm"; break;
        case 5: wrong.topicSlot = 0; break;
        }
        EXPECT_THROW((void)catalog.resolve(wrong, program, source), Exception);
    }
}

UNIT_TEST(MM8PromotionBindings, DarkElfSealsBothCompletionWritesAndFollowupQuestClearBeforeLaterRecipients) {
    const auto classForms = forms();
    const auto definitions = darkElfBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, DarkElfQuestScripts().program(), definitions);
    for (int fault = 0; fault < 6; ++fault) {
        auto script = DarkElfQuestScripts();
        switch (fault) {
        case 0: script.initial[42].data.variable_descr.value = 430; break;
        case 1: script.initial[43].data.variable_descr.value = 40; break;
        case 2: script.initial[44].data.npc_topic_descr.event_id = 733; break;
        case 3: script.followup[6].data.variable_descr.value = 40; break;
        case 4: script.followup[7].who = CHOOSE_PLAYER1; break;
        case 5: script.followup[28].target_step = 30; break;
        }
        EXPECT_THROW((void)catalog.resolve(darkElfScope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, script.program(), definitions), Exception);
    }
}

UNIT_TEST(MM8PromotionQuestStage, DarkElfPublishesBothFlagsWithNewOnlyFeedbackAndTheActualFifthCarrier) {
    const auto classForms = forms();
    const auto program = DarkElfQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, darkElfBindings());
    for (int prior = 0; prior < 4; ++prior) {
        mm8::PromotionQuestSnapshot input;
        input.family = mm8::PromotionQuestFamily::DARK_ELF;
        input.recipients = {recipient(0, {10, std::nullopt}), recipient(50, source), recipient(2, {2, std::nullopt}),
            recipient(3, honorary), recipient(4, {4, std::nullopt})};
        input.occupiedRosterIds = {0, 50, 2, 3, 4};
        input.npcTopics = {25, 733};
        input.activeQuest = false; // No invented active-quest prerequisite in the native reward.
        input.completionQuest = prior & 1;
        input.secondaryCompletionQuest = prior & 2;
        input.completionQuestHasText = input.secondaryCompletionQuestHasText = true;
        const auto stage = mm8::stagePromotionQuest(darkElfScope(), catalog, classForms, program, input);
        EXPECT_EQ(stage.replyTextId, 801);
        EXPECT_EQ(stage.activeQuest, false);
        EXPECT_EQ(stage.completionQuest, true);
        EXPECT_EQ(stage.secondaryCompletionQuest, true);
        EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{38, 733}));
        EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{11, std::nullopt}));
        EXPECT_EQ(patchFor(stage, 50).identity, target);
        EXPECT_EQ(patchFor(stage, 50).experience, 35000u);
        EXPECT_EQ(patchFor(stage, 3).experience, 25000u);
        EXPECT_FALSE(stage.heldItem);
        std::vector<int> steps;
        for (const auto &effect : stage.feedback) {
            if (effect.kind == mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT ||
                effect.kind == mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_ADD) {
                steps.push_back(effect.step);
                EXPECT_EQ(effect.instanceId, "test:instance-4");
            }
        }
        std::vector<int> expected = {41};
        if (!(prior & 1)) expected.push_back(42);
        if (!(prior & 2)) expected.push_back(43);
        EXPECT_EQ(steps, expected);
        EXPECT_EQ(stage.questBookFlashing.has_value(), prior != 3);
        EXPECT_EQ(input.npcTopics, (std::array<int, 3>{25, 733})); // Pure staging leaves the source intact.
    }
}

UNIT_TEST(MM8PromotionQuestStage, DarkElfFollowupRefusalPreservesQuestAndSuccessClearsItUnderTheGateHolder) {
    const auto classForms = forms();
    const auto program = DarkElfQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, darkElfBindings());
    mm8::PromotionQuestSnapshot input;
    input.family = mm8::PromotionQuestFamily::DARK_ELF;
    input.recipients = {recipient(0, {10, std::nullopt}), recipient(50, source)};
    input.occupiedRosterIds = {50, 0};
    input.npcTopics = {38, 733};
    input.activeQuest = true;
    const auto refused = mm8::stagePromotionQuest(darkElfScope(733), catalog, classForms, program, input);
    EXPECT_EQ(refused.replyTextId, 802);
    EXPECT_FALSE(refused.activeQuest);
    EXPECT_TRUE(refused.recipients.empty());
    input.recipients[1].awards.honorary = true;
    const auto stage = mm8::stagePromotionQuest(darkElfScope(733), catalog, classForms, program, input);
    EXPECT_EQ(stage.replyTextId, 803);
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_FALSE(stage.completionQuest);
    EXPECT_FALSE(stage.secondaryCompletionQuest);
    EXPECT_FALSE(stage.npcTopics);
    EXPECT_EQ(patchFor(stage, 0).identity, (mm8::ClassFormIdentity{11, std::nullopt}));
    EXPECT_FALSE(patchFor(stage, 0).experience);
    ASSERT_FALSE(stage.feedback.empty());
    EXPECT_EQ(stage.feedback.front().step, 6);
    EXPECT_EQ(stage.feedback.front().instanceId, "test:instance-50");
    EXPECT_EQ(stage.feedback.front().kind, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_QUEST_SUBTRACT);
    EXPECT_TRUE(std::ranges::is_sorted(stage.feedback, {}, &mm8::PromotionQuestFeedback::step));
}

UNIT_TEST(MM8PromotionQuestStage, LichSealsDistinctSitesBootstrapAndOriginalFourthFifthBranches) {
    const auto classForms = forms();
    LichQuestScripts scripts;
    const auto valid = scripts.program();
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, valid, lichBindings()));
    for (int changed : {0, 1, 2, 3, 4}) {
        auto mutation = scripts;
        if (changed == 0)
            mutation.initial[22].target_step = 24; // A tempting uniform fifth-selector correction is not authored.
        if (changed == 1)
            mutation.followup[19].target_step = 21;
        if (changed == 2)
            mutation.followup[23].target_step = 27; // Original honorary fifth reaches the missing-jar reply.
        if (changed == 3)
            mutation.bootstrap[2].data.npc_topic_descr.index = 1;
        if (changed == 4)
            mutation.followup[54].data.variable_descr.value = 611;
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, mutation.program(), lichBindings()), Exception);
    }
    auto pair = lichBindings();
    pair.pop_back();
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, valid, pair), Exception);
    pair = lichBindings();
    pair[1].scope.topicSlot = 1; // Adjacent Vampire route is not Lich provenance.
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, valid, pair), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, LichJarChecksUseSelectedBodyOrSharedHeldAndPreserveOriginalBranchBypass) {
    const auto classForms = forms();
    const auto program = LichQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, lichBindings());
    for (bool followup : {false, true}) {
        for (bool fourthPromotes : {false, true}) {
            for (bool fifthPromotes : {false, true}) {
                for (bool fourthJar : {false, true}) {
                    for (bool fifthJar : {false, true}) {
                        mm8::PromotionQuestSnapshot input;
                        input.family = mm8::PromotionQuestFamily::LICH;
                        input.npcTopics = {89, 738};
                        input.recipients = {recipient(0, honorary), recipient(1, honorary), recipient(2, honorary),
                            recipient(3, fourthPromotes ? source : honorary), recipient(4, fifthPromotes ? source : honorary)};
                        input.occupiedRosterIds = {0, 1, 2, 3, 4};
                        input.recipients[0].awards.honorary = true;
                        addQuestItem(input.recipients[0], 0, static_cast<ItemId>(611));
                        if (fourthJar)
                            addQuestItem(input.recipients[3], 0, static_cast<ItemId>(628));
                        if (fifthJar)
                            addQuestItem(input.recipients[4], 0, static_cast<ItemId>(628));
                        const bool succeeds = fourthPromotes ? fourthJar : fifthPromotes ? fifthJar : !followup;
                        const auto result = mm8::stagePromotionQuest(lichScope(followup ? 738 : 89), catalog, classForms, program, input);
                        EXPECT_EQ(result.outcome == mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED, succeeds);
                        EXPECT_EQ(result.replyTextId, succeeds ? (followup ? 906 : 904) : 903);
                        if (!succeeds) {
                            EXPECT_TRUE(result.recipients.empty());
                            EXPECT_TRUE(result.feedback.empty());
                            EXPECT_FALSE(result.activeQuest);
                        }
                    }
                }
            }
        }
    }
}

UNIT_TEST(MM8PromotionQuestStage, LichHeldJarAuthorizesEveryPrecheckWithoutReservingSuppliesAndTerminalOrderStaysNative) {
    const auto classForms = forms();
    const auto program = LichQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, lichBindings());
    mm8::PromotionQuestSnapshot input;
    input.family = mm8::PromotionQuestFamily::LICH;
    input.npcTopics = {89, 738};
    input.activeQuest = true;
    input.promotionAwardHasText = input.honoraryAwardHasText = true;
    for (size_t slot = 0; slot < 5; ++slot) {
        input.recipients.push_back(recipient(slot, slot % 2 ? mm8::ClassFormIdentity{0, std::nullopt} : source));
        input.occupiedRosterIds.push_back(slot);
    }
    input.heldItem = ownedQuestItem(71, 83, static_cast<ItemId>(628));
    addQuestItem(input.recipients[0], 0, static_cast<ItemId>(611));
    const auto stage = mm8::stagePromotionQuest(lichScope(), catalog, classForms, program, input);
    EXPECT_EQ(stage.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_COMPLETED);
    ASSERT_TRUE(stage.heldItem);
    EXPECT_EQ(stage.heldItem->itemId, ITEM_NULL);
    EXPECT_EQ(stage.heldItem->maxCharges, 71);
    EXPECT_EQ(stage.heldItem->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 83);
    for (size_t slot = 0; slot < 5; ++slot) {
        const auto &patch = patchFor(stage, slot);
        EXPECT_EQ(patch.identity, slot % 2 ? (mm8::ClassFormIdentity{1, std::nullopt}) : target);
        EXPECT_EQ(patch.experience, 35000u);
        EXPECT_TRUE(patch.awards->promotion);
    }
    EXPECT_EQ(feedbackCount(stage, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_CLEAR_HELD_CURSOR), 1u);
    EXPECT_EQ(stage.feedback.back().step, 78);
    EXPECT_EQ(stage.feedback.back().instanceId, "test:instance-0");
    EXPECT_EQ(stage.npcTopics, (std::array<int, 3>{742, 738}));
    EXPECT_EQ(stage.activeQuest, false);
    EXPECT_EQ(patchFor(stage, 0).inventory->size(), 0);
    // With the quest item held and jars in every selected inventory, its cursor cleanup precedes quest feedback.
    input.heldItem = ownedQuestItem(79, 89, static_cast<ItemId>(611));
    for (auto &row : input.recipients) {
        row.inventory.clear();
        addQuestItem(row, 0, static_cast<ItemId>(628));
    }
    const auto heldQuest = mm8::stagePromotionQuest(lichScope(), catalog, classForms, program, input);
    ASSERT_GE(heldQuest.feedback.size(), 2u);
    EXPECT_EQ(heldQuest.feedback[heldQuest.feedback.size() - 2].step, 77);
    EXPECT_EQ(heldQuest.feedback.back().step, 78);
    EXPECT_EQ(heldQuest.heldItem->maxCharges, 79);
    input.heldItem = {};
    const auto missingQuest = mm8::stagePromotionQuest(lichScope(), catalog, classForms, program, input);
    EXPECT_EQ(missingQuest.replyTextId, 902); // Party quest item is tested before any selected jar prerequisite.
    EXPECT_TRUE(missingQuest.recipients.empty());
}

UNIT_TEST(MM8PromotionQuestStage, LichFollowupAwardGatePrecedesJarChecksAndExcludesFirstWithoutExperienceOrQuestWrites) {
    const auto classForms = forms();
    const auto program = LichQuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, lichBindings());
    mm8::PromotionQuestSnapshot input;
    input.family = mm8::PromotionQuestFamily::LICH;
    input.npcTopics = {742, 738};
    input.recipients = {recipient(0, source), recipient(50, source)};
    input.occupiedRosterIds = {0, 50};
    auto result = mm8::stagePromotionQuest(lichScope(738), catalog, classForms, program, input);
    EXPECT_EQ(result.replyTextId, 905);
    input.recipients[0].awards.honorary = true;
    result = mm8::stagePromotionQuest(lichScope(738), catalog, classForms, program, input);
    EXPECT_EQ(result.replyTextId, 903);
    input.heldItem = ownedQuestItem(19, 23, static_cast<ItemId>(628));
    result = mm8::stagePromotionQuest(lichScope(738), catalog, classForms, program, input);
    EXPECT_EQ(result.replyTextId, 903); // Empty fifth's authored false-class jump still reaches the missing reply.
    input.fixEmptyTargets = false;
    result = mm8::stagePromotionQuest(lichScope(738), catalog, classForms, program, input);
    EXPECT_EQ(result.replyTextId, 906); // Repeated inactive-slot fallback selects zero with a shared held jar.
    EXPECT_EQ(patchFor(result, 0).identity, target);
    EXPECT_EQ(patchFor(result, 50).identity, target);
    EXPECT_FALSE(result.activeQuest);
    EXPECT_FALSE(result.npcTopics);
    EXPECT_EQ(feedbackCount(result, mm8::PromotionQuestFeedbackKind::PROMOTION_QUEST_FEEDBACK_EXPERIENCE), 0u);
}

UNIT_TEST(MM8PromotionBindings, KnightOriginalPairKeepsItsAuthorityAndRelocationRequiresAllSevenExplicitSites) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog original(GameTitle::MM8, classForms, program, bindings());
    const auto definitions = relocatedKnightBindings();
    ASSERT_EQ(definitions.size(), 7u);
    const mm8::PromotionQuestBindingCatalog complete(GameTitle::MM8, classForms, program, definitions);
    for (const auto &definition : definitions) {
        EXPECT_EQ(complete.resolve(definition.scope, program, source).promotion->target, target);
        if (definition.scope.nativeNpcId != 19)
            EXPECT_THROW((void)original.resolve(definition.scope, program, source), Exception);
    }
    for (size_t missing = 0; missing < definitions.size(); ++missing) {
        auto incomplete = definitions;
        incomplete.erase(incomplete.begin() + missing);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, incomplete), Exception);
    }
    auto wrong = definitions;
    wrong.back().scope.eventId = 58; // The substitute resident authors only follow-up, never an initial reward.
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, program, wrong), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, KnightSubstituteFollowupOwnsItsFirstColumnAndInitialWritesNeverChangeIt) {
    const auto program = QuestScripts().program();
    const auto classForms = forms();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, relocatedKnightBindings());
    auto input = snapshot();
    input.npcTopics = {58, 58, 735};
    const auto initial = mm8::stagePromotionQuest(relocatedKnightScope(58, 1), catalog, classForms, program, input);
    EXPECT_EQ(initial.npcTopics, (std::array<int, 3>{735, 735, 735}));
    input.npcTopics = *initial.npcTopics;
    input.recipients[0].awards.honorary = true;
    const auto followup = mm8::stagePromotionQuest(relocatedKnightScope(735, 3), catalog, classForms, program, input);
    ASSERT_EQ(followup.recipients.size(), 1u);
    EXPECT_EQ(patchFor(followup, 50).identity, target);
    EXPECT_FALSE(followup.npcTopics);
    EXPECT_FALSE(followup.activeQuest);
    input.npcTopics[2] = 58;
    EXPECT_THROW((void)mm8::stagePromotionQuest(relocatedKnightScope(735, 3), catalog, classForms, program, input), Exception);
}

UNIT_TEST(MM8PromotionQuestStage, RepairedCauriSealsRelocationAndKeepsCompletionFallbackInformationalOnly) {
    const auto classForms = forms();
    const auto program = repairedDarkElfProgram();
    auto definitions = darkElfBindings();
    definitions[0].scope.npcHouseId = 304;
    auto relocated = definitions[0];
    relocated.scope.surface = MM8NpcTopicSurface::HOUSE;
    relocated.scope.surfaceHouseId = 304;
    relocated.scope.loadedMapId = 3;
    relocated.scope.mapFilename = "out03.odm";
    definitions.push_back(relocated);
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, classForms, program, definitions);
    mm8::PromotionQuestSnapshot input;
    input.family = mm8::PromotionQuestFamily::DARK_ELF;
    input.recipients = {recipient(0, {10, std::nullopt}), recipient(50, source)};
    input.occupiedRosterIds = {0, 50};
    input.npcTopics = {25, 733};
    input.completionQuest = true; // Rescued before receiving/finishing the promotion quest.
    input.cauriRescueOrder = true;
    input.cauriHouse = 304;
    const auto stage = mm8::stagePromotionQuest(definitions[0].scope, catalog, classForms, program, input);
    EXPECT_EQ(stage.cauriHouse, 0);
    EXPECT_EQ(stage.secondaryCompletionQuest, true);
    EXPECT_EQ(patchFor(stage, 50).identity, target);
    EXPECT_EQ(patchFor(stage, 50).experience, 35000u);
    for (bool completed : {false, true}) {
        input.completionQuest = completed;
        const auto refused = mm8::stagePromotionQuest(definitions[1].scope, catalog, classForms, program, input);
        EXPECT_EQ(refused.outcome, mm8::PromotionQuestOutcome::PROMOTION_QUEST_OUTCOME_MISSING_AWARD);
        EXPECT_EQ(refused.replyTextId, completed ? 920 : 919);
        EXPECT_TRUE(refused.recipients.empty());
        EXPECT_FALSE(refused.cauriHouse);
        EXPECT_FALSE(refused.activeQuest);
    }
    input.cauriHouse = 0;
    EXPECT_THROW((void)mm8::stagePromotionQuest(definitions[0].scope, catalog, classForms, program, input), Exception);
    EXPECT_THROW((void)catalog.resolve(darkElfScope(), program, source), Exception);
    for (int fault = 0; fault < 4; ++fault) {
        auto changed = program;
        // Rebuild by value: an arbitrary modified provider cannot borrow the canonical GF scope.
        EvtProgram altered;
        for (int event : {25, 733})
            for (auto ir : changed.function(event)) {
                if (fault == 0 && event == 25 && ir.step == 45) ir.data.npc_move_descr.location_id = static_cast<HouseId>(1);
                if (fault == 1 && event == 733 && ir.step == 32) ir.data.variable_descr.value = 430;
                if (fault == 2 && event == 733 && ir.step == 35) ir.data.text_id = 919;
                if (fault == 3 && event == 25 && ir.step == 42) ir.data.variable_descr.value = 39;
                altered.add(event, ir);
            }
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, classForms, altered, definitions), Exception);
    }
}
