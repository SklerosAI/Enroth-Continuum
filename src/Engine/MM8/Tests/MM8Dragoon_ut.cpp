#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8Skills.h"
#include "Utility/Exception.h"

namespace {
mm8::ClassFormNativeContext nativeContext() {
    mm8::ClassFormNativeContext context;
    context.effectiveRankCaps.fill(60);
    for (int native = 0; native < mm8::kClassCount; ++native) {
        context.names[native] = "Synthetic native " + std::to_string(native);
        context.classes.hpBase[native] = 10 + native;
        context.classes.hpPerLevel[native] = native + 1;
        context.classes.spBase[native] = 20 + native;
        context.classes.spPerLevel[native] = native + 2;
        context.classes.manaAttribute[native] = mm8::ManaAttribute::None;
        context.classes.masteryCaps[native].fill(2);
        for (int stat = 0; stat < mm8::kStatCount; ++stat)
            context.classes.startingStats[native][stat] = {10 + stat, 30 + stat, stat % 2 + 1, 1};
    }
    context.classes.masteryCaps[4][7] = 2; // Independent copied native Knight/Champion Blaster ceilings.
    context.classes.masteryCaps[5][7] = 3;
    for (int i = 0; i < mm8::kConditionCount; ++i)
        context.combat.conditionOrder[i] = i;
    context.combat.ageThresholds = {50, 100, 150, 65535};
    return context;
}
} // namespace

UNIT_TEST(MM8Dragoon, TwoStableFormsCopyNativeKnightRestrictionsAndIndependentBaseFinalGrowth) {
    const auto context = nativeContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    const auto forms = mm8::dragoonForms(context);
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, forms);
    ASSERT_EQ(catalog.registeredForms().size(), 2u);
    for (bool promoted : {false, true}) {
        const auto &form = forms[promoted];
        const auto &knight = native.resolve(promoted ? 5 : 4).rules;
        EXPECT_EQ(form.identity, mm8::dragoonClass(promoted));
        ASSERT_TRUE(form.identity.form);
        EXPECT_EQ(form.identity.form->id, promoted ? "enroth:dragon-knight" : "enroth:dragoon");
        EXPECT_EQ(form.identity.form->version, 1u);
        EXPECT_EQ(form.identity.nativeShadow, promoted ? 5 : 4);
        EXPECT_EQ(form.rules.name, promoted ? "Dragon Knight" : "Dragoon");
        EXPECT_EQ(form.rules.hpBase, 40);
        EXPECT_EQ(form.rules.hpPerLevel, promoted ? 8 : 4);
        EXPECT_EQ(form.rules.spBase, 5);
        EXPECT_EQ(form.rules.spPerLevel, promoted ? 5 : 2);
        EXPECT_EQ(form.rules.minimumMana, 5);
        EXPECT_EQ(form.rules.manaAttribute, mm8::ManaAttribute::Intellect);
        for (int stat = 0; stat < mm8::kStatCount; ++stat) {
            EXPECT_EQ(form.rules.startingStats[stat].base, knight.startingStats[stat].base);
            EXPECT_EQ(form.rules.startingStats[stat].max, knight.startingStats[stat].max);
            EXPECT_EQ(form.rules.startingStats[stat].cost, knight.startingStats[stat].cost);
            EXPECT_EQ(form.rules.startingStats[stat].gain, knight.startingStats[stat].gain);
        }
        EXPECT_EQ(form.rules.allowedRestrictedArtifacts, knight.allowedRestrictedArtifacts);
        EXPECT_EQ(form.rules.resistanceAdditions, knight.resistanceAdditions);
        EXPECT_EQ(form.rules.resistance65000Mask, knight.resistance65000Mask);
        EXPECT_EQ(form.rules.highResistance, knight.highResistance);
        EXPECT_EQ(form.rules.primaryAttack, knight.primaryAttack);
        EXPECT_EQ(form.rules.spellAccess, knight.spellAccess);
        EXPECT_EQ(form.rules.trainingFactor, knight.trainingFactor);
        EXPECT_EQ(form.rules.effectiveRankCaps, knight.effectiveRankCaps);
    }
    EXPECT_EQ(catalog.playerCreationForms(), (std::vector<mm8::ClassFormIdentity>{mm8::dragoonClass(false)}));
    ASSERT_EQ(forms[0].promotions.size(), 1u);
    EXPECT_EQ(forms[0].promotions[0].target, forms[1].identity);
    EXPECT_EQ(forms[0].promotions[0].vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
    EXPECT_TRUE(forms[1].promotions.empty());
    EXPECT_EQ(native.resolve(4).rules.hpBase, context.classes.hpBase[4]);
    EXPECT_EQ(native.resolve(4).rules.minimumMana, 0);
}

UNIT_TEST(MM8Dragoon, CompleteSemanticSkillsGiveOnlySpearAirAndPreservePaidProgression) {
    const auto forms = mm8::dragoonForms(nativeContext());
    // MM8 native order0..38. These independent complete expected rows reject accidental native-shadow inheritance,
    // unsupported racial/Regeneration skills and a reintroduced elemental melee or extra school policy.
    const std::array<std::array<int, 39>, 2> caps = {{
        {{1, 2, 2, 2, 3, 2, 1, 2, 2, 1, 2, 2, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 2, 0, 1, 0, 1, 2, 3, 0, 1, 2}},
        {{1, 2, 2, 3, 4, 2, 1, 3, 3, 1, 2, 4, 0, 4, 4, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 1, 3, 3, 2, 2, 0, 1, 0, 1, 2, 4, 0, 1, 2}}
    }};
    std::array<int, 39> starting = {};
    for (int native : {4, 13})
        starting[native] = 2; // Spear / Air, Novice only. No Water, Light, book or higher mastery grant.
    for (int native : {5, 11, 14, 26, 28, 29, 31, 35, 38})
        starting[native] = 1; // Exact optional choices from the established MM7 career, translated to MM8.
    for (bool promoted : {false, true}) {
        EXPECT_EQ(forms[promoted].rules.masteryCaps, caps[promoted]);
        EXPECT_EQ(forms[promoted].rules.startingSkills, starting);
        EXPECT_EQ(std::ranges::count(forms[promoted].rules.startingSkills, 2), 2);
        EXPECT_EQ(std::ranges::count(forms[promoted].rules.startingSkills, 1), 9);
    }
}

UNIT_TEST(MM8Dragoon, DisabledCatalogDoesNotFallBackToKnightOrGuessAnUnregisteredForm) {
    const auto context = nativeContext();
    const mm8::ClassFormCatalog disabled(GameTitle::MM8, context, {});
    for (bool promoted : {false, true}) {
        const auto identity = mm8::dragoonClass(promoted);
        EXPECT_TRUE(mm8::isDragoonFormId(identity.form->id));
        EXPECT_THROW(disabled.resolve(identity.nativeShadow, identity.form), Exception);
    }
    EXPECT_FALSE(mm8::isDragoonFormId("enroth:dragoon-extra"));
    EXPECT_FALSE(mm8::isDragoonFormId("test:dragoon"));
    EXPECT_FALSE(mm8::isDragoonFormId("enroth:minotaur-light"));
}
