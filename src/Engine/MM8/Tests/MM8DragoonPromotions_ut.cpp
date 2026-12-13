#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "MM8PromotionQuestTestData.h"
#include "MM8EnhancedMinotaurTestData.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"

#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8DragoonPromotions.h"
#include "Utility/Exception.h"

namespace {
mm8::ClassFormNativeContext dragoonContext() {
    auto result = nativeContext();
    result.effectiveRankCaps.fill(60);
    return result;
}

mm8::ClassFormCatalog dragoonCatalog(bool independent = false) {
    const auto context = dragoonContext();
    const auto builtins = mm8::dragoonForms(context);
    std::vector<mm8::ClassFormDefinition> definitions(builtins.begin(), builtins.end());
    if (independent) {
        const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
        definitions.push_back({honorary, native.resolve(4).rules, {}});
    }
    return mm8::ClassFormCatalog(GameTitle::MM8, context, definitions);
}

EvtProgram syntheticProgram(bool changedKnight = false) {
    // Existing independent typed fixtures describe all eight sealed contracts. They contain no native text/bytes.
    auto knight = QuestScripts();
    if (changedKnight)
        knight.initial[15].data.variable_descr.value = 1; // Changed honorary XP, all other sealed families unchanged.
    auto result = knight.program();
    ClericQuestScripts().appendTo(result);
    TrollQuestScripts().appendTo(result);
    MinotaurQuestScripts().appendTo(result);
    VampireQuestScripts().appendTo(result);
    DragonQuestScripts().appendTo(result);
    DarkElfQuestScripts().appendTo(result);
    LichQuestScripts().appendTo(result);
    return result;
}
} // namespace

UNIT_TEST(MM8DragoonPromotions, AllTwentyFiveCompiledSitesGiveOnlyKnightAnExactPromotionEdge) {
    const auto definitions = mm8::dragoonPromotionBindings();
    ASSERT_EQ(definitions.size(), 25u);
    const std::map<int, int> expectedEvents = {
        {58, 3}, {735, 4}, {81, 1}, {737, 1}, {36, 1}, {734, 1}, {71, 1}, {740, 1},
        {90, 1}, {739, 1}, {62, 3}, {736, 3}, {25, 1}, {733, 1}, {89, 1}, {738, 1}
    };
    std::map<int, int> events;
    int promotedRoles = 0;
    for (const auto &definition : definitions) {
        EXPECT_NO_THROW(mm8::promotionQuestRouteSite(definition.scope));
        EXPECT_EQ(definition.scope.title, GameTitle::MM8);
        EXPECT_EQ(definition.scope.source, EVT_SOURCE_GLOBAL);
        ++events[definition.scope.eventId];
        ASSERT_EQ(definition.participants.size(), 2u);
        for (bool promoted : {false, true}) {
            const auto &participant = definition.participants[promoted];
            EXPECT_EQ(participant.source, mm8::dragoonClass(promoted));
            const bool promote = !promoted && (definition.scope.eventId == 58 || definition.scope.eventId == 735);
            EXPECT_EQ(participant.role, promote ? mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE :
                mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY);
            if (promote) {
                ++promotedRoles;
                ASSERT_TRUE(participant.target);
                EXPECT_EQ(*participant.target, mm8::dragoonClass(true));
            } else {
                EXPECT_FALSE(participant.target);
            }
        }
    }
    EXPECT_EQ(events, expectedEvents);
    EXPECT_EQ(promotedRoles, 7); // Three initial Knight sites and four exact follow-up sites; no bootstrap alias.
}

UNIT_TEST(MM8DragoonPromotions, IndependentSyntheticProgramsAdmitExactEdgesAndRejectOtherClassAuthority) {
    const auto forms = dragoonCatalog();
    auto program = syntheticProgram();
    auto definitions = mm8::dragoonPromotionBindings();
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms, program, definitions);
    ASSERT_FALSE(catalog.empty());
    const auto retainedScope = definitions.front().scope;
    const auto replay = syntheticProgram();
    for (const auto &definition : definitions) {
        for (bool promoted : {false, true}) {
            const auto &binding = catalog.resolve(definition.scope, program, mm8::dragoonClass(promoted));
            const bool promote = !promoted && (definition.scope.eventId == 58 || definition.scope.eventId == 735);
            if (promote) {
                ASSERT_TRUE(binding.promotion);
                EXPECT_EQ(binding.promotion->source, mm8::dragoonClass(false));
                EXPECT_EQ(binding.promotion->target, mm8::dragoonClass(true));
                EXPECT_EQ(binding.promotion->vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
            } else {
                EXPECT_FALSE(binding.promotion);
            }
        }
        EXPECT_THROW(catalog.resolve(definition.scope, program, mm8::ClassFormIdentity{4, std::nullopt}), Exception);
    }
    definitions.clear();
    program.clear();
    EXPECT_TRUE(catalog.resolve(retainedScope, replay, mm8::dragoonClass(false)).promotion); // Copied ownership.
    auto wrongVersion = mm8::dragoonClass(false);
    ++wrongVersion.form->version;
    EXPECT_THROW(catalog.resolve(retainedScope, replay, wrongVersion), Exception);
    auto wrongShadow = mm8::dragoonClass(false);
    wrongShadow.nativeShadow = 6;
    EXPECT_THROW(catalog.resolve(retainedScope, replay, wrongShadow), Exception);
    auto unscoped = retainedScope;
    unscoped.eventId = 71; // Another family must use its own exact NPC/site, never just a known event ID.
    EXPECT_THROW(catalog.resolve(unscoped, replay, mm8::dragoonClass(false)), Exception);
    const auto changed = syntheticProgram(true);
    EXPECT_THROW(catalog.resolve(retainedScope, changed, mm8::dragoonClass(false)), Exception);
}

UNIT_TEST(MM8DragoonPromotions, AuthoredParticipantsAreCopiedAndReservedSourcesCannotOverrideAnyRole) {
    const mm8::PromotionQuestBindingDefinition authored{scope(), {
        {honorary, mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}}};
    auto input = std::vector{authored};
    const auto definitions = mm8::dragoonPromotionBindings(input);
    ASSERT_EQ(definitions.size(), 25u);
    ASSERT_EQ(input.size(), 1u);
    ASSERT_EQ(input.front().participants.size(), 1u);
    const auto found = std::ranges::find(definitions, scope(), &mm8::PromotionQuestBindingDefinition::scope);
    ASSERT_NE(found, definitions.end());
    ASSERT_EQ(found->participants.size(), 3u);
    EXPECT_EQ(found->participants.front().source, honorary);
    EXPECT_EQ(found->participants.front().role, mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY);
    const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, dragoonCatalog(true), syntheticProgram(), definitions);
    EXPECT_FALSE(catalog.resolve(scope(), syntheticProgram(), honorary).promotion);
    input.clear();
    EXPECT_FALSE(catalog.resolve(scope(), syntheticProgram(), honorary).promotion);
    for (bool promoted : {false, true}) {
        auto collision = authored;
        collision.participants.front().source = mm8::dragoonClass(promoted);
        EXPECT_THROW(mm8::dragoonPromotionBindings(std::span(&collision, 1)), Exception);
        ++collision.participants.front().source.form->version;
        collision.participants.front().source.nativeShadow = 6;
        EXPECT_THROW(mm8::dragoonPromotionBindings(std::span(&collision, 1)), Exception);
    }
    EXPECT_THROW(mm8::dragoonPromotionBindings(definitions), Exception); // Repeated composition never duplicates sources.
}

UNIT_TEST(MM8DragoonPromotions, BothBuiltinFamiliesSelectOnlyTheAuditedRescuedCauriScope) {
    const auto context = enhancedMinotaurTestContext();
    const auto minotaurs = mm8::enhancedMinotaurForms(context);
    const auto dragoons = mm8::dragoonForms(context);
    std::vector<mm8::ClassFormDefinition> definitions(minotaurs.begin(), minotaurs.end());
    definitions.insert(definitions.end(), dragoons.begin(), dragoons.end());
    const mm8::ClassFormCatalog forms(GameTitle::MM8, context, definitions);
    for (bool rescued : {false, true}) {
        auto program = QuestScripts().program();
        ClericQuestScripts().appendTo(program);
        TrollQuestScripts().appendTo(program);
        MinotaurQuestScripts().appendTo(program);
        VampireQuestScripts().appendTo(program);
        DragonQuestScripts().appendTo(program);
        LichQuestScripts().appendTo(program);
        const auto darkElf = rescued ? repairedDarkElfProgram() : DarkElfQuestScripts().program();
        for (int event : {25, 733})
            for (const auto &ir : darkElf.function(event))
                program.add(event, ir);
        const auto bindings = mm8::dragoonPromotionBindings(mm8::enhancedMinotaurPromotionBindings({}, &program), &program);
        const mm8::PromotionQuestBindingCatalog catalog(GameTitle::MM8, forms, program, bindings);
        auto scope = darkElfScope();
        scope.npcHouseId = rescued ? 304 : 0;
        for (const auto &identity : {mm8::dragoonClass(false),
             mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false),
             mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK, false)}) {
            EXPECT_EQ(catalog.resolve(scope, program, identity).role, mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY);
            auto wrong = scope;
            wrong.npcHouseId = rescued ? 0 : 304;
            EXPECT_THROW((void)catalog.resolve(wrong, program, identity), Exception);
        }
    }
}
