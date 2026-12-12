#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "MM8EnhancedMinotaurTestData.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8EnhancedMinotaur, FourStableFormsKeepNativeBodiesAndUseIndependentClericMagicInputs) {
    const auto context = enhancedMinotaurTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    const auto definitions = mm8::enhancedMinotaurForms(context);
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    ASSERT_EQ(catalog.registeredForms().size(), 4u);
    const std::array<std::string, 4> expectedIds = {"enroth:minotaur-light", "enroth:minotaur-lord-light",
        "enroth:minotaur-dark", "enroth:minotaur-lord-dark"};
    for (size_t i = 0; i < definitions.size(); ++i) {
        const auto &form = definitions[i];
        const bool promoted = i % 2;
        const int minotaur = promoted ? 9 : 8;
        const int cleric = promoted ? 3 : 2;
        ASSERT_TRUE(form.identity.form);
        EXPECT_EQ(form.identity.form->id, expectedIds[i]);
        EXPECT_EQ(form.identity.form->version, 1u);
        EXPECT_EQ(form.identity.nativeShadow, minotaur);
        EXPECT_EQ(form.rules.hpBase, context.classes.hpBase[minotaur]);
        EXPECT_EQ(form.rules.hpPerLevel, context.classes.hpPerLevel[minotaur]);
        EXPECT_NE(form.rules.hpBase, context.classes.hpBase[cleric]);
        EXPECT_EQ(form.rules.spBase, context.classes.spBase[cleric]);
        EXPECT_EQ(form.rules.spPerLevel, context.classes.spPerLevel[cleric]);
        EXPECT_NE(form.rules.spBase, context.classes.spBase[minotaur]);
        EXPECT_EQ(form.rules.manaAttribute, mm8::ManaAttribute::Personality);
        EXPECT_EQ(form.rules.allowedRestrictedArtifacts, native.resolve(minotaur).rules.allowedRestrictedArtifacts);
        EXPECT_EQ(form.rules.resistanceAdditions, native.resolve(minotaur).rules.resistanceAdditions);
        EXPECT_EQ(form.rules.highResistance, native.resolve(minotaur).rules.highResistance);
        EXPECT_EQ(form.rules.primaryAttack, native.resolve(minotaur).rules.primaryAttack);
        EXPECT_EQ(form.rules.effectiveRankCaps, context.effectiveRankCaps);
        EXPECT_EQ(form.rules.trainingFactor, promoted ? 2 : 1);
        for (int stat = 0; stat < mm8::kStatCount; ++stat) {
            EXPECT_EQ(form.rules.startingStats[stat].base, context.classes.startingStats[minotaur][stat].base);
            EXPECT_EQ(form.rules.startingStats[stat].cost, context.classes.startingStats[minotaur][stat].cost);
            EXPECT_EQ(form.rules.startingStats[stat].gain, context.classes.startingStats[minotaur][stat].gain);
        }
    }
}

UNIT_TEST(MM8EnhancedMinotaur, SelfAndChosenPathProgressWithoutGrantingTheOtherSchoolOrWrongPromotion) {
    const auto context = enhancedMinotaurTestContext();
    const auto definitions = mm8::enhancedMinotaurForms(context);
    for (size_t i = 0; i < definitions.size(); ++i) {
        const auto &form = definitions[i];
        const bool promoted = i % 2;
        const bool dark = i >= 2;
        for (int skill : {16, 17, 18, dark ? 20 : 19}) { // Independent native Spirit/Mind/Body/Light/Dark indices.
            EXPECT_EQ(form.rules.masteryCaps[skill], promoted ? 4 : 3);
            EXPECT_EQ(form.rules.startingSkills[skill], 1); // A choice, not an automatic learned skill or mastery.
        }
        EXPECT_EQ(form.rules.masteryCaps[dark ? 19 : 20], 0);
        EXPECT_EQ(form.rules.startingSkills[dark ? 19 : 20], 0);
        EXPECT_EQ(form.rules.masteryCaps[28], promoted ? 4 : 3); // Meditation.
        EXPECT_EQ(form.rules.masteryCaps[11], 3); // Plate.
        EXPECT_EQ(form.rules.masteryCaps[35], 3); // Armsmaster.
        EXPECT_EQ(form.rules.masteryCaps[8], 0); // Shield.
        EXPECT_EQ(form.rules.masteryCaps[3], promoted ? 4 : context.classes.masteryCaps[8][3]);
        EXPECT_EQ(std::ranges::count(form.rules.startingSkills, 2), 2);
        EXPECT_EQ(form.playerCreation, !promoted);
        if (promoted) {
            EXPECT_TRUE(form.promotions.empty());
        } else {
            ASSERT_EQ(form.promotions.size(), 1u);
            EXPECT_EQ(form.promotions[0].target, definitions[i + 1].identity);
            EXPECT_EQ(form.promotions[0].vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
        }
    }
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    EXPECT_EQ(catalog.playerCreationForms(), (std::vector<mm8::ClassFormIdentity>{definitions[2].identity, definitions[0].identity}));
    const mm8::ClassFormCatalog disabled(GameTitle::MM8, context, {});
    EXPECT_THROW(disabled.resolve(8, definitions[0].identity.form), Exception);
    EXPECT_EQ(disabled.resolve(8).rules.masteryCaps, context.classes.masteryCaps[8]);
    EXPECT_THROW(mm8::enhancedMinotaurClass(static_cast<mm8::EnhancedMinotaurPath>(99), false), Exception);
}
