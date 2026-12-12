#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "MM8EnhancedMinotaurTestData.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/PartyCharacters.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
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

UNIT_TEST(MM8EnhancedMinotaur, AdoptionPreservesRetainedNativeInactiveAdditionalAndIndependentRegisteredOwners) {
    const auto context = enhancedMinotaurTestContext();
    auto definitions = mm8::enhancedMinotaurForms(context);
    std::vector<mm8::ClassFormDefinition> selected(definitions.begin(), definitions.end());
    auto independent = definitions[0];
    independent.identity = {8, mm8::ClassFormRef{"test:independent-minotaur", 3}};
    independent.playerCreation = false;
    independent.promotions.clear();
    selected.push_back(independent);
    const mm8::ClassFormCatalog forms(GameTitle::MM8, context, selected);
    const MM8InventoryContext items(std::span<const MM8InventoryItemDefinition>{});
    PartyCharacters roster;
    roster.configureForTitle(GameTitle::MM8);
    roster.rosterAt(0).classType = CLASS_MM8_MINOTAUR;
    roster.rosterAt(49).classType = CLASS_MM8_MINOTAUR_LORD;
    roster.rosterAt(49).health = 17;
    roster.rosterAt(49).mana = 0;
    roster.rosterAt(49).uSkillPoints = 23;
    roster.rosterAt(7).classType = CLASS_MM8_MINOTAUR;
    roster.rosterAt(7).mm8ClassForm = independent.identity.form;
    roster.rosterAt(8).classType = CLASS_MM8_MINOTAUR;
    roster.rosterAt(8).mm8ClassForm = definitions[2].identity.form; // Existing Dark choice survives a Light default.
    const auto binding = roster.mm8BindingForRoster(49);
    Character extra;
    extra.classType = CLASS_MM8_MINOTAUR;
    extra.experience = 1234;
    const std::array extras = {extra};
    const std::array<MM8ForkCharacterBinding, 1> bindings = {{{"test:extra-minotaur", "test:definition", 2, 50}}};
    const std::array<uint8_t, 1> paid = {1};
    roster = roster.withMM8AdditionalCharacters(extras, bindings, paid);
    roster.setActiveRosterIds(std::array<size_t, 1>{0});
    mm8::adoptEnhancedMinotaurRoster(&roster, forms, items, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
    EXPECT_EQ(roster.rosterAt(0).mm8ClassForm, definitions[0].identity.form);
    EXPECT_EQ(roster.rosterAt(49).mm8ClassForm, definitions[1].identity.form);
    EXPECT_EQ(roster.rosterAt(50).mm8ClassForm, definitions[0].identity.form);
    EXPECT_EQ(roster.rosterAt(7).mm8ClassForm, independent.identity.form);
    EXPECT_EQ(roster.rosterAt(8).mm8ClassForm, definitions[2].identity.form);
    EXPECT_EQ(roster.rosterAt(49).health, 17);
    EXPECT_EQ(roster.rosterAt(49).mana, 0);
    EXPECT_EQ(roster.rosterAt(49).uSkillPoints, 23);
    EXPECT_EQ(roster.rosterAt(50).experience, 1234);
    EXPECT_EQ(roster.mm8BindingForRoster(49).instanceId, binding.instanceId);
    EXPECT_EQ(roster.mm8BindingForRoster(49).definitionVersion, binding.definitionVersion);
    EXPECT_EQ(roster.mm8BindingForRoster(50).instanceId, "test:extra-minotaur");
    EXPECT_TRUE(roster.mm8FirstHirePaid(50));
    EXPECT_EQ(roster.size(), 1u);
}

UNIT_TEST(MM8EnhancedMinotaur, OppositePathOrForbiddenEquipmentRefusesBeforeAnyNativeBodyChanges) {
    const auto context = enhancedMinotaurTestContext();
    const auto definitions = mm8::enhancedMinotaurForms(context);
    const mm8::ClassFormCatalog forms(GameTitle::MM8, context, definitions);
    const std::array<MM8InventoryItemDefinition, 1> itemDefinitions = {{{{static_cast<ItemId>(1), ITEM_TYPE_HELMET}, {1, 1}}}};
    const MM8InventoryContext items(itemDefinitions);
    PartyCharacters roster;
    roster.configureForTitle(GameTitle::MM8);
    roster.rosterAt(0).classType = CLASS_MM8_MINOTAUR;
    roster.rosterAt(49).classType = CLASS_MM8_MINOTAUR;
    roster.rosterAt(49).setSkillValue(SKILL_DARK, CombinedSkillValue::novice());
    EXPECT_THROW(mm8::adoptEnhancedMinotaurRoster(&roster, forms, items,
        mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT), mm8::SessionCompatibilityError);
    EXPECT_FALSE(roster.rosterAt(0).mm8ClassForm);
    EXPECT_FALSE(roster.rosterAt(49).mm8ClassForm);
    EXPECT_EQ(roster.rosterAt(49).getSkillValue(SKILL_DARK), CombinedSkillValue::novice());
    roster.rosterAt(49).setSkillValue(SKILL_DARK, CombinedSkillValue::none());
    Item helmet;
    helmet.itemId = static_cast<ItemId>(1); // Explicit synthetic type, not a real-game item definition.
    roster.rosterAt(49).inventory.equip(ITEM_SLOT_HELMET, helmet);
    EXPECT_THROW(mm8::adoptEnhancedMinotaurRoster(&roster, forms, items,
        mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT), mm8::SessionCompatibilityError);
    EXPECT_FALSE(roster.rosterAt(0).mm8ClassForm);
    EXPECT_FALSE(roster.rosterAt(49).mm8ClassForm);
    EXPECT_EQ(roster.rosterAt(49).inventory.entry(ITEM_SLOT_HELMET)->itemId, helmet.itemId);
    (void)roster.rosterAt(49).inventory.take(roster.rosterAt(49).inventory.entry(ITEM_SLOT_HELMET));
    mm8::adoptEnhancedMinotaurRoster(&roster, forms, items, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK);
    EXPECT_EQ(roster.rosterAt(0).mm8ClassForm, definitions[2].identity.form);
    EXPECT_EQ(roster.rosterAt(49).mm8ClassForm, definitions[2].identity.form);
}

UNIT_TEST(MM8EnhancedMinotaur, ClassEquipmentPolicyAndSealedQuestParticipantsCannotDependOnAppearanceOrAuthorOverrides) {
    const auto definitions = mm8::enhancedMinotaurForms(enhancedMinotaurTestContext());
    for (const auto &definition : definitions) {
        for (ItemType type : {ITEM_TYPE_HELMET, ITEM_TYPE_BOOTS, ITEM_TYPE_SHIELD})
            EXPECT_FALSE(mm8::enhancedMinotaurAllowsItemType(definition.identity, type));
        EXPECT_TRUE(mm8::enhancedMinotaurAllowsItemType(definition.identity, ITEM_TYPE_ARMOUR));
        EXPECT_GE(definition.rules.masteryCaps[10], 1); // Chain remains learnable through ordinary mastery.
    }
    EXPECT_TRUE(mm8::enhancedMinotaurAllowsItemType({8, std::nullopt}, ITEM_TYPE_HELMET));
    EXPECT_TRUE(mm8::enhancedMinotaurAllowsItemType({8, mm8::ClassFormRef{"test:independent", 1}}, ITEM_TYPE_SHIELD));
    const auto bindings = mm8::enhancedMinotaurPromotionBindings();
    ASSERT_FALSE(bindings.empty());
    for (const auto &binding : bindings) {
        EXPECT_NO_THROW(mm8::promotionQuestRouteSite(binding.scope));
        ASSERT_EQ(binding.participants.size(), 4u);
        const bool minotaur = mm8::promotionQuestFamilyForEvent(binding.scope.eventId) == mm8::PromotionQuestFamily::MINOTAUR;
        for (const auto &participant : binding.participants) {
            const bool promote = minotaur && participant.source.nativeShadow == 8;
            EXPECT_EQ(participant.role, promote ? mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE :
                mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY);
            if (promote) {
                ASSERT_TRUE(participant.target);
                EXPECT_EQ(participant.target->nativeShadow, 9);
                EXPECT_EQ(participant.target->form->id, participant.source.form->id == "enroth:minotaur-light" ?
                    "enroth:minotaur-lord-light" : "enroth:minotaur-lord-dark");
            } else {
                EXPECT_FALSE(participant.target);
            }
        }
    }
    EXPECT_THROW(mm8::enhancedMinotaurPromotionBindings(std::span(bindings).first(1)), Exception);
    auto authored = bindings.front();
    authored.participants = {{{8, mm8::ClassFormRef{"test:independent", 1}}, mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt}};
    const auto combined = mm8::enhancedMinotaurPromotionBindings(std::span(&authored, 1));
    EXPECT_EQ(combined.front().participants.size(), 5u);
}
