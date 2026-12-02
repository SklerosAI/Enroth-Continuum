#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8PromotionBindings.h"

#include "Utility/Exception.h"

namespace {

// Typed synthetic contract fixtures: no native bytecode, resource text, live NPC/provider or game session.
struct QuestScripts {
    std::array<EvtInstruction, 62> initial;
    std::array<EvtInstruction, 31> followup;

    QuestScripts() {
        for (auto route : {std::span<EvtInstruction>(initial), std::span<EvtInstruction>(followup)})
            for (size_t step = 0; step < route.size(); ++step) {
                route[step] = EvtInstruction(EVENT_Exit);
                route[step].gameTitle = GameTitle::MM8;
                route[step].step = step;
            }
        auto var = [](auto &route, int step, EvtOpcode opcode, EvtVariable type, int value, int target = 0) {
            route[step].opcode = opcode;
            route[step].data.variable_descr = {type, value};
            route[step].target_step = target;
        };
        auto who = [](auto &route, int step, EvtTargetCharacter target) {
            route[step].opcode = EVENT_ForPartyMember;
            route[step].who = target;
        };
        auto jmp = [](auto &route, int step, int target) {
            route[step].opcode = EVENT_Jmp;
            route[step].target_step = target;
        };
        auto text = [](auto &route, int step, int id) {
            route[step].opcode = EVENT_ShowMessage;
            route[step].data.text_id = id;
        };
        var(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 73, 3);
        for (int step : {1, 3}) {
            initial[step].opcode = EVENT_SetCanShowDialogItem;
            initial[step].data.can_show_npc_dialogue = step == 3;
            initial[step + 1].opcode = EVENT_EndCanShowDialogItem;
        }
        who(initial, 5, CHOOSE_PARTY);
        var(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 539, 9);
        text(initial, 7, 101);
        var(initial, 9, EVENT_Compare, VAR_QBits_QuestsDone, 22, 12);
        text(initial, 10, 102);
        jmp(initial, 11, 13);
        text(initial, 12, 103);
        const std::array targets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 13 + 9 * slot;
            who(initial, start, targets[slot]);
            var(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 5);
            var(initial, start + 2, EVENT_Add, VAR_Experience, 35000);
            var(initial, start + 3, EVENT_Add, VAR_Award, 24);
            jmp(initial, start + 4, start + 9);
            var(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
            var(initial, start + 6, EVENT_Add, VAR_Experience, 50000);
            var(initial, start + 7, EVENT_Add, VAR_Award, 23);
            var(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 539);
        }
        var(initial, 58, EVENT_Subtract, VAR_QBits_QuestsDone, 70);
        for (int step : {59, 60}) {
            initial[step].opcode = EVENT_SetNPCTopic;
            initial[step].data.npc_topic_descr = {step == 59 ? 19 : 65, 2, 735};
        }
        who(followup, 0, CHOOSE_PLAYER1);
        var(followup, 1, EVENT_Compare, VAR_Award, 23, 5);
        var(followup, 2, EVENT_Compare, VAR_Award, 24, 5);
        text(followup, 3, 201);
        text(followup, 5, 202);
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 6 * (slot - 1);
            who(followup, start, targets[slot]);
            var(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 4);
            var(followup, start + 2, EVENT_Add, VAR_Award, 24);
            jmp(followup, start + 3, start + 6);
            var(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
            var(followup, start + 5, EVENT_Add, VAR_Award, 23);
        }
    }

    EvtProgram program() const {
        EvtProgram result;
        for (const auto &ir : initial)
            result.add(58, ir);
        for (const auto &ir : followup)
            result.add(735, ir);
        return result;
    }
};

mm8::ClassFormNativeContext nativeContext() {
    mm8::ClassFormNativeContext result;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        result.names[cls] = "Synthetic native";
        result.classes.manaAttribute[cls] = mm8::ManaAttribute::None;
        for (auto &stat : result.classes.startingStats[cls])
            stat = {13, 25, 1, 1};
    }
    return result;
}

const mm8::ClassFormIdentity source{4, mm8::ClassFormRef{"example:dragoon", 1}};
const mm8::ClassFormIdentity target{7, mm8::ClassFormRef{"example:promoted", 2}};
const mm8::ClassFormIdentity honorary{4, mm8::ClassFormRef{"example:scholar", 3}};

mm8::ClassFormCatalog forms() {
    const auto context = nativeContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    std::vector<mm8::ClassFormDefinition> definitions;
    for (const auto &identity : {source, target, honorary})
        definitions.push_back({identity, native.resolve(identity.nativeShadow).rules, {}});
    definitions[0].promotions = {{target}, {{5, std::nullopt}}};
    return mm8::ClassFormCatalog(GameTitle::MM8, context, definitions);
}

mm8::PromotionQuestScope scope(int eventId = 58) {
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, eventId, 19, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 2, "d16.blv"};
}

std::vector<mm8::PromotionQuestBindingDefinition> bindings() {
    using enum mm8::PromotionQuestRole;
    return {{scope(), {{source, PROMOTION_QUEST_ROLE_PROMOTE, target}, {honorary, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}}},
        {scope(735), {{target, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}, {source, PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}}}};
}

} // namespace

UNIT_TEST(MM8PromotionBindings, CopiesExactEdgesAndIndependentInitialFollowupPoliciesWithoutOwningInputs) {
    auto definitions = bindings();
    auto script = QuestScripts();
    auto selected = script.program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms(), selected, definitions);
    definitions[0].participants[0].target = mm8::ClassFormIdentity{5, std::nullopt};
    definitions.clear();
    selected.clear();
    // Forms and all definition inputs have died/changed; only copied scope, signatures and checked plans remain.
    const auto &promote = catalog.resolve(scope(), script.program(), source);
    ASSERT_TRUE(promote.promotion);
    EXPECT_EQ(promote.promotion->source, source);
    EXPECT_EQ(promote.promotion->target, target);
    EXPECT_EQ(promote.promotion->vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
    EXPECT_FALSE(catalog.resolve(scope(735), script.program(), source).promotion);
    EXPECT_FALSE(catalog.resolve(scope(735), script.program(), target).promotion);
    EXPECT_FALSE(catalog.resolve(scope(), script.program(), honorary).promotion);
    EXPECT_FALSE(catalog.empty());
}

UNIT_TEST(MM8PromotionBindings, UnknownSameShadowVersionsAndNativeSourcesNeverAcquirePromotionAliases) {
    const auto selected = QuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms(), selected, bindings());
    for (const auto &identity : {mm8::ClassFormIdentity{4, std::nullopt},
            mm8::ClassFormIdentity{4, mm8::ClassFormRef{"example:other", 1}},
            mm8::ClassFormIdentity{4, mm8::ClassFormRef{"example:dragoon", 2}},
            mm8::ClassFormIdentity{5, source.form}, target})
        EXPECT_THROW((void)catalog.resolve(scope(), selected, identity), Exception);
    const mm8::PromotionQuestBindingCatalog inactive(GameTitle::MM8, forms(), EvtProgram(), {});
    EXPECT_TRUE(inactive.empty());
    EXPECT_THROW((void)inactive.resolve(scope(), selected, source), Exception);
}

UNIT_TEST(MM8PromotionBindings, EveryContextDimensionIsExactAndUnknownScopesRefuseAtAdmissionAndLookup) {
    const auto selected = QuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms(), selected, bindings());
    std::vector<mm8::PromotionQuestScope> invalid(11, scope());
    invalid[0].title = GameTitle::MM7;
    invalid[1].source = EVT_SOURCE_MAP;
    invalid[2].eventId = 59;
    invalid[3].nativeNpcId = 65;
    invalid[4].surface = MM8NpcTopicSurface::STREET;
    invalid[5].surfaceHouseId = 178;
    invalid[6].npcHouseId = 0;
    invalid[7].loadedMapId = 5;
    invalid[8].topicSlot = 1;
    invalid[9].mapFilename = "out05.odm";
    invalid[10].surface = static_cast<MM8NpcTopicSurface>(-1);
    for (const auto &wrong : invalid) {
        EXPECT_THROW((void)catalog.resolve(wrong, selected, source), Exception);
        auto definitions = bindings();
        definitions[0].scope = wrong;
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, forms(), selected, definitions), Exception);
    }
    EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM6, forms(), selected, bindings()), Exception);
}

UNIT_TEST(MM8PromotionBindings, AdmissionRejectsMissingPairsDuplicatePoliciesNonedgesAndUnknownVersions) {
    const auto selected = QuestScripts().program();
    for (int failure = 0; failure < 12; ++failure) {
        auto definitions = bindings();
        switch (failure) {
        case 0: definitions.pop_back(); break;
        case 1: definitions[1].scope = definitions[0].scope; break;
        case 2: definitions[0].participants.push_back(definitions[0].participants[0]); break;
        case 3: definitions[0].participants.clear(); break;
        case 4: definitions[0].participants[0].target.reset(); break;
        case 5: definitions[0].participants[1].target = target; break;
        case 6: definitions[0].participants[0].target = honorary; break;
        case 7: definitions[0].participants[0].target->form->version++; break;
        case 8: definitions[0].participants[0].source.form->version++; break;
        case 9: definitions[0].participants[0].source.form.reset(); break;
        case 10: definitions[0].participants[0].role = static_cast<mm8::PromotionQuestRole>(-1); break;
        case 11: definitions[0].participants[1].role = mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_UNSPECIFIED; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, forms(), selected, definitions), Exception);
    }
    auto conversion = bindings();
    conversion[0].participants[0].target = mm8::ClassFormIdentity{5, std::nullopt};
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms(), selected, conversion);
    EXPECT_EQ(catalog.resolve(scope(), selected, source).promotion->target, (mm8::ClassFormIdentity{5, std::nullopt}));
}

UNIT_TEST(MM8PromotionBindings, SealedProgramRejectsLateFifthChangesFollowupSlotZeroAndUnsupportedEffects) {
    const auto selected = QuestScripts().program();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms(), selected, bindings());
    for (int failure = 0; failure < 10; ++failure) {
        auto script = QuestScripts();
        switch (failure) {
        case 0: script.initial[55].data.variable_descr.value++; break; // Last participant's XP.
        case 1: script.initial[57].data.variable_descr.value++; break; // Last removal identity.
        case 2: script.initial[59].data.npc_topic_descr.event_id++; break;
        case 3: script.initial[50].target_step--; break;
        case 4: script.followup[6].who = CHOOSE_PLAYER1; break; // Would promote excluded slot0.
        case 5: script.followup[29].opcode = EVENT_PressAnyKey; break;
        case 6: script.initial[54].step = 53; break; // Duplicate/missing late step.
        case 7: script.initial[0].gameTitle = GameTitle::MM7; break;
        case 8: script.initial[58].opcode = EVENT_Add; break;
        case 9: script.initial[12].str = "unsupported operand"; break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW((void)catalog.resolve(scope(), script.program(), source), Exception);
        EXPECT_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, forms(), script.program(), bindings()), Exception);
    }
    auto textOnly = QuestScripts();
    textOnly.followup[5].data.text_id++; // Still a supported typed shape, but no longer this catalog's signature.
    EXPECT_THROW((void)catalog.resolve(scope(), textOnly.program(), source), Exception);
    EXPECT_NO_THROW((void)mm8::PromotionQuestBindingCatalog(GameTitle::MM8, forms(), textOnly.program(), bindings()));
    EXPECT_NO_THROW((void)catalog.resolve(scope(), selected, source)); // No refusal mutates the frozen owner.
}
