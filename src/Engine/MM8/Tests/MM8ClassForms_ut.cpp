#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CreationRules.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/Objects/ItemEnums.h"

#include "Utility/Exception.h"

static mm8::ClassFormNativeContext formTestContext() {
    mm8::ClassFormNativeContext result;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        result.names[cls] = "Synthetic native " + std::to_string(cls);
        result.descriptions[cls] = "Synthetic description " + std::to_string(cls);
        result.classes.hpBase[cls] = 10 + cls;
        result.classes.hpPerLevel[cls] = 1 + cls;
        result.classes.spBase[cls] = 20 + cls;
        result.classes.spPerLevel[cls] = 2 + cls;
        result.classes.manaAttribute[cls] = static_cast<mm8::ManaAttribute>(cls % 3);
        for (int stat = 0; stat < mm8::kStatCount; ++stat)
            result.classes.startingStats[cls][stat] = {10 + stat, 30 + stat, 1 + stat % 2, 1};
        for (int skill = 0; skill < mm8::kSkillCount; ++skill)
            result.classes.masteryCaps[cls][skill] = (cls + skill) % 5;
    }
    for (int family = 0; family < mm8::kClassFamilyCount; ++family)
        for (int skill = 0; skill < mm8::kSkillCount; ++skill)
            result.classes.startingSkills[family][skill] = (family + skill) % 3;
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        result.effectiveRankCaps[skill] = 63 - skill % 4;
    for (int i = 0; i < mm8::kConditionCount; ++i)
        result.combat.conditionOrder[i] = mm8::kConditionCount - i - 1;
    result.combat.weaponRecovery[0] = 27;
    result.combat.ageThresholds = {50, 100, 150, 65535};
    result.combat.ageStatPercent[0] = {100, 90, 80, 70};
    result.combat.conditionStatPercent[0][0] = 42;
    result.combat.statBonusSteps[0] = {10, 2};
    return result;
}

static mm8::ClassFormDefinition formTestDefinition(const mm8::ClassFormCatalog &native, std::string id, int shadow = 4) {
    mm8::ClassFormDefinition result;
    result.identity = {shadow, mm8::ClassFormRef{std::move(id), 7}};
    result.rules = native.resolve(shadow).rules;
    result.rules.name = "Independent registered form";
    return result;
}

UNIT_TEST(MM8ClassForms, AllSixteenNativeFormsKeepSelectedRulesAndExplicitPromotionIdentities) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, {});
    ASSERT_EQ(catalog.nativeForms().size(), 16);
    EXPECT_TRUE(catalog.registeredForms().empty());
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        const auto &form = catalog.resolve(cls);
        EXPECT_EQ(&form, &catalog.resolve(cls));
        EXPECT_EQ(form.identity.nativeShadow, cls);
        EXPECT_FALSE(form.identity.form);
        EXPECT_EQ(form.rules.name, context.names[cls]);
        EXPECT_EQ(form.rules.description, context.descriptions[cls]);
        EXPECT_EQ(form.rules.hpBase, context.classes.hpBase[cls]);
        EXPECT_EQ(form.rules.hpPerLevel, context.classes.hpPerLevel[cls]);
        EXPECT_EQ(form.rules.spBase, context.classes.spBase[cls]);
        EXPECT_EQ(form.rules.spPerLevel, context.classes.spPerLevel[cls]);
        EXPECT_EQ(form.rules.minimumMana, 0);
        EXPECT_EQ(form.rules.manaAttribute, context.classes.manaAttribute[cls]);
        EXPECT_EQ(form.rules.startingSkills, context.classes.startingSkills[cls / 2]);
        EXPECT_EQ(form.rules.masteryCaps, context.classes.masteryCaps[cls]);
        EXPECT_EQ(form.rules.effectiveRankCaps, context.effectiveRankCaps);
        EXPECT_EQ(form.rules.trainingFactor, cls % 2 + 1);
        for (int stat = 0; stat < 7; ++stat) {
            const auto &actual = form.rules.startingStats[stat];
            const auto &expected = context.classes.startingStats[cls][stat];
            EXPECT_EQ(actual.base, expected.base);
            EXPECT_EQ(actual.max, expected.max);
            EXPECT_EQ(actual.cost, expected.cost);
            EXPECT_EQ(actual.gain, expected.gain);
        }
        ASSERT_EQ(form.promotions.size(), cls % 2 ? 0 : 1);
        if (cls % 2 == 0) {
            EXPECT_EQ(form.promotions[0].target, (mm8::ClassFormIdentity{cls + 1, std::nullopt}));
            EXPECT_EQ(form.promotions[0].vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
        }
    }
    EXPECT_EQ(catalog.combatRules().weaponRecovery, context.combat.weaponRecovery);
    EXPECT_EQ(catalog.combatRules().ageThresholds, context.combat.ageThresholds);
    EXPECT_EQ(catalog.combatRules().ageStatPercent, context.combat.ageStatPercent);
    EXPECT_EQ(catalog.combatRules().conditionOrder, context.combat.conditionOrder);
    EXPECT_EQ(catalog.combatRules().conditionStatPercent, context.combat.conditionStatPercent);
    EXPECT_EQ(catalog.combatRules().statBonusSteps[0].threshold, 10);
    EXPECT_EQ(catalog.combatRules().statBonusSteps[0].bonus, 2);
}

UNIT_TEST(MM8ClassForms, NativeClassTraitsRemainIndependentOfAppearanceAndGetterSentinels) {
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, formTestContext(), {});
    // Independent native numeric masks, in Fire/Air/Water/Earth/Spirit/Mind/Body order.
    const std::array<unsigned, 7> additions = {0x0C00, 0x0C00, 0x0C00, 0x0CC0, 0x033F, 0x0300, 0x03C0};
    const std::array<unsigned, 7> sentinels = {0, 0, 0, 0, 0, 0x3002, 0x0002};
    const std::array<unsigned, 8> artifactClasses = {0x0300, 0x3000, 0x0C00, 0x0030, 0x000C, 0x0002, 0x0003, 0x0C00};
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        const auto &form = catalog.resolve(cls);
        unsigned mask = 0;
        for (int resistance = 0; resistance < 7; ++resistance) {
            EXPECT_EQ(form.rules.resistanceAdditions[resistance], additions[resistance] & (1u << cls) ? 5 : 0);
            if (sentinels[resistance] & (1u << cls))
                mask |= 1u << resistance;
        }
        EXPECT_EQ(form.rules.resistance65000Mask, mask);
        EXPECT_EQ(form.rules.highResistance == mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000, cls == 1);
        EXPECT_EQ(form.rules.primaryAttack == mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED, cls >= 14);
        for (size_t artifact = 0; artifact < mm8::kClassRestrictedArtifacts.size(); ++artifact) {
            const int id = mm8::kClassRestrictedArtifacts[artifact];
            EXPECT_EQ(mm8::classFormAllowsArtifact(form, id), !!(artifactClasses[artifact] & (1u << cls)));
            // Native class eligibility composes with the separately owned appearance restriction across all faces.
            for (int face = 0; face < 30; ++face)
                for (int type = 0; type <= static_cast<int>(ITEM_TYPE_LAST); ++type)
                    EXPECT_EQ(mm8::canWear(face, *mm8::engineClass(cls), static_cast<ItemType>(type), id),
                        mm8::canWear(face, *mm8::engineClass(cls), static_cast<ItemType>(type), 1) && mm8::classFormAllowsArtifact(form, id));
        }
        EXPECT_TRUE(mm8::classFormAllowsArtifact(form, 1));
    }
}

UNIT_TEST(MM8ClassForms, RegisteredRulesAreCompleteValuesRatherThanNativeShadowInheritance) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto knight = formTestDefinition(native, "test:unusual-knight");
    knight.rules.allowedRestrictedArtifacts.fill(false);
    knight.rules.allowedRestrictedArtifacts[0] = true;
    knight.rules.hpPerLevel = 99;
    knight.rules.trainingFactor = 3;
    knight.rules.masteryCaps[0] = 4;
    knight.rules.resistanceAdditions[0] = 65535;
    knight.rules.resistance65000Mask = 1;
    knight.promotions = {{{15, std::nullopt}}};
    auto dragon = formTestDefinition(native, "test:grounded-dragon", 14);
    dragon.rules.primaryAttack = mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON;
    const std::array definitions = {knight, dragon};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    const auto &resolved = catalog.resolve(4, knight.identity.form);
    EXPECT_EQ(resolved.rules.hpPerLevel, 99);
    EXPECT_EQ(resolved.rules.trainingFactor, 3);
    EXPECT_EQ(resolved.rules.masteryCaps[0], 4);
    EXPECT_EQ(resolved.rules.resistanceAdditions[0], 65535);
    EXPECT_EQ(resolved.rules.resistance65000Mask, 1);
    EXPECT_TRUE(mm8::classFormAllowsArtifact(resolved, 504));
    EXPECT_FALSE(mm8::classFormAllowsArtifact(resolved, 515));
    EXPECT_TRUE(mm8::classFormAllowsArtifact(catalog.resolve(4), 515));
    EXPECT_EQ(catalog.resolve(14, dragon.identity.form).rules.primaryAttack,
        mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON);
    EXPECT_EQ(resolved.promotions[0].target.nativeShadow, 15);
    EXPECT_THROW(catalog.resolve(5, knight.identity.form), Exception);
    EXPECT_THROW(catalog.resolve(4, mm8::ClassFormRef{"test:unusual-knight", 8}), Exception);
    EXPECT_THROW(catalog.resolve(4, mm8::ClassFormRef{"test:missing", 7}), Exception);
}

UNIT_TEST(MM8ClassForms, CopiedLifetimeAndShuffledInsertionPreserveStableIdentitiesAndVersions) {
    auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto a = formTestDefinition(native, "test:alpha");
    auto b = formTestDefinition(native, "test:beta", 14);
    std::vector definitions = {b, a};
    std::optional<mm8::ClassFormCatalog> retained;
    {
        const mm8::ClassFormCatalog original(GameTitle::MM8, context, definitions);
        retained.emplace(original);
    }
    context.names[4] = "Mutated caller";
    context.classes.hpBase[4] = 255;
    context.combat.weaponRecovery[0] = 999;
    definitions[1].rules.name = "Mutated caller form";
    EXPECT_EQ(retained->resolve(4).rules.hpBase, 14);
    EXPECT_EQ(retained->resolve(4).rules.name, "Synthetic native 4");
    EXPECT_EQ(retained->resolve(4, a.identity.form).rules.name, "Independent registered form");
    EXPECT_EQ(retained->combatRules().weaponRecovery[0], 27);
    std::vector shuffled = {a, b};
    const mm8::ClassFormCatalog reverse(GameTitle::MM8, formTestContext(), shuffled);
    EXPECT_EQ(retained->registeredForms(), reverse.registeredForms());
    shuffled.insert(shuffled.begin(), formTestDefinition(native, "test:aardvark", 0));
    const mm8::ClassFormCatalog expanded(GameTitle::MM8, formTestContext(), shuffled);
    EXPECT_EQ(expanded.resolve(4, a.identity.form).identity, retained->resolve(4, a.identity.form).identity);
    EXPECT_EQ(expanded.resolve(14, b.identity.form).identity, retained->resolve(14, b.identity.form).identity);
    EXPECT_EQ(expanded.resolve(4, a.identity.form).rules.hpBase, retained->resolve(4, a.identity.form).rules.hpBase);
}

UNIT_TEST(MM8ClassForms, RegistrationBatchRefusesMalformedOrReservedIdentitiesWithoutReplacingExistingCatalog) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    const auto good = formTestDefinition(native, "test:kept");
    const std::array initial = {good};
    mm8::ClassFormCatalog retained(GameTitle::MM8, context, initial);
    for (const std::string &id : {"", "missing", "Upper:form", "a:", ":b", "a:b:c", "mm8:reserved", "1test:form", "a:bad/value"}) {
        auto bad = formTestDefinition(native, id);
        const std::array batch = {good, bad};
        EXPECT_THROW(retained = mm8::ClassFormCatalog(GameTitle::MM8, context, batch), Exception);
        EXPECT_EQ(retained.registeredForms(), (std::vector<mm8::ClassFormRef>{*good.identity.form}));
    }
    for (int kind = 0; kind < 6; ++kind) {
        auto bad = formTestDefinition(native, "test:bad");
        if (kind == 0) bad.identity.form->version = 0;
        if (kind == 1) bad.identity.form->id.assign(129, 'a');
        if (kind == 2) bad.identity.form.reset();
        if (kind == 3) bad.identity.nativeShadow = -1;
        if (kind == 4) bad.identity.nativeShadow = 16;
        if (kind == 5) bad.identity.form = mm8::ClassFormRef{"test:kept", 99};
        const std::array batch = {good, bad};
        EXPECT_THROW(retained = mm8::ClassFormCatalog(GameTitle::MM8, context, batch), Exception);
        EXPECT_EQ(retained.resolve(4, good.identity.form).identity, good.identity);
    }
    EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM7, context, {}), Exception);
    EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM6, context, {}), Exception);
    EXPECT_THROW(retained.resolve(-1), Exception);
    EXPECT_THROW(retained.resolve(16), Exception);
}

UNIT_TEST(MM8ClassForms, UnsupportedRuleMechanicsAndLateNativeContextErrorsAreRejected) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    using Rules = mm8::ClassFormRules;
    const std::vector<std::function<void(Rules &)>> mutations = {
        [](Rules &r) { r.name.clear(); }, [](Rules &r) { r.name = std::string("a\0b", 3); },
        [](Rules &r) { r.description.assign(4096, 'x'); }, [](Rules &r) { r.hpBase = -1; },
        [](Rules &r) { r.hpPerLevel = 256; }, [](Rules &r) { r.spBase = -1; }, [](Rules &r) { r.spPerLevel = 256; },
        [](Rules &r) { r.manaAttribute = static_cast<mm8::ManaAttribute>(99); },
        [](Rules &r) { r.minimumMana = -1; }, [](Rules &r) { r.minimumMana = 256; },
        [](Rules &r) { r.minimumMana = 5; r.manaAttribute = mm8::ManaAttribute::None; },
        [](Rules &r) { r.startingStats[6].max = 9; }, [](Rules &r) { r.startingStats[6].base = 128; },
        [](Rules &r) { r.startingStats[6].cost = 0; }, [](Rules &r) { r.startingStats[6].gain = 128; },
        [](Rules &r) { r.startingSkills[38] = 3; }, [](Rules &r) { r.masteryCaps[38] = 5; },
        [](Rules &r) { r.effectiveRankCaps[38] = 64; }, [](Rules &r) { r.trainingFactor = 0; },
        [](Rules &r) { r.trainingFactor = 256; }, [](Rules &r) { r.resistanceAdditions[6] = -1; },
        [](Rules &r) { r.resistanceAdditions[6] = 65536; }, [](Rules &r) { r.resistance65000Mask = 128; },
        [](Rules &r) { r.highResistance = static_cast<mm8::ClassHighResistancePolicy>(99); },
        [](Rules &r) { r.primaryAttack = static_cast<mm8::ClassPrimaryAttackPolicy>(99); },
        [](Rules &r) { r.spellAccess = static_cast<mm8::ClassSpellAccessPolicy>(99); },
    };
    for (size_t index = 0; index < mutations.size(); ++index) {
        SCOPED_TRACE(index);
        auto bad = formTestDefinition(native, "test:bad");
        mutations[index](bad.rules);
        const std::array batch = {bad};
        EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM8, context, batch), Exception);
    }
    for (int kind = 0; kind < 7; ++kind) {
        auto bad = context;
        if (kind == 0) bad.classes.masteryCaps[15][38] = 5;
        if (kind == 1) bad.effectiveRankCaps[38] = -1;
        if (kind == 2) bad.combat.weaponRecovery.back() = -1;
        if (kind == 3) bad.combat.conditionOrder.back() = 18;
        if (kind == 4) bad.combat.conditionStatPercent.back().back() = 256;
        if (kind == 5) bad.combat.ageStatPercent.back().back() = -1;
        if (kind == 6) bad.combat.statBonusSteps.back().threshold = 1;
        EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM8, bad, {}), Exception);
    }
}

UNIT_TEST(MM8ClassForms, PromotionGraphRequiresExactTargetsAndSupportedEffectsBeforePublication) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    const auto a = formTestDefinition(native, "test:a");
    const auto b = formTestDefinition(native, "test:b", 14);
    for (int kind = 0; kind < 8; ++kind) {
        std::array batch = {a, b};
        batch[0].promotions = {{b.identity}};
        if (kind == 0) batch[0].promotions[0].target.form->id = "test:missing";
        if (kind == 1) batch[0].promotions[0].target.form->version = 8;
        if (kind == 2) batch[0].promotions[0].target.nativeShadow = 4;
        if (kind == 3) batch[0].promotions = {{{16, std::nullopt}}};
        if (kind == 4) batch[0].promotions = {{a.identity}};
        if (kind == 5) batch[1].promotions = {{a.identity}};
        if (kind == 6) batch[0].promotions.push_back(batch[0].promotions[0]);
        if (kind == 7) batch[0].promotions[0].vitals = static_cast<mm8::ClassPromotionVitalsPolicy>(99);
        EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM8, context, batch), Exception);
    }
    std::array valid = {a, b};
    valid[0].promotions = {{b.identity}};
    valid[1].promotions = {{{5, std::nullopt}}};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, valid);
    EXPECT_EQ(catalog.resolve(4, a.identity.form).promotions[0].target, b.identity);
    EXPECT_EQ(catalog.resolve(14, b.identity.form).promotions[0].target, (mm8::ClassFormIdentity{5, std::nullopt}));
}

UNIT_TEST(MM8ClassForms, LongPromotionChainsAreCheckedWithoutRecursiveStackUse) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    std::vector<mm8::ClassFormDefinition> chain;
    for (int index = 0; index < 2048; ++index)
        chain.push_back(formTestDefinition(native, "test:form-" + std::to_string(index)));
    for (size_t index = 0; index + 1 < chain.size(); ++index)
        chain[index].promotions = {{chain[index + 1].identity}};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, chain);
    EXPECT_EQ(catalog.registeredForms().size(), chain.size());
    chain.back().promotions = {{chain.front().identity}};
    EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM8, context, chain), Exception);
}

static mm8::ClassFormDefinition startingForm(const mm8::ClassFormCatalog &native, std::string id) {
    auto result = formTestDefinition(native, std::move(id));
    result.playerCreation = true;
    result.rules.startingSkills.fill(0);
    result.rules.startingSkills[0] = result.rules.startingSkills[3] = 2;
    result.rules.startingSkills[5] = result.rules.startingSkills[12] = 1;
    result.rules.masteryCaps.fill(4);
    result.rules.effectiveRankCaps.fill(63);
    for (auto &stat : result.rules.startingStats)
        stat = {10, 30, 1, 1};
    return result;
}

UNIT_TEST(MM8ClassForms, StartingChoicesAreExplicitCopiedOptInsInStableIdentityOrder) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    auto z = startingForm(native, "test:z");
    auto a = startingForm(native, "test:a");
    auto hidden = startingForm(native, "test:hidden-promoted");
    hidden.playerCreation = false;
    const std::array definitions = {z, hidden, a};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, context, definitions);
    EXPECT_EQ(catalog.playerCreationForms(), (std::vector<mm8::ClassFormIdentity>{a.identity, z.identity}));
    EXPECT_EQ(catalog.registeredForms().size(), 3u);
    z.playerCreation = false;
    a.rules.startingSkills.fill(0);
    EXPECT_EQ(catalog.playerCreationForms().size(), 2u);
    EXPECT_TRUE(native.playerCreationForms().empty());
}

UNIT_TEST(MM8ClassForms, StartingOptInRefusesUnfinishableSkillsStatsAndDisplayBeforeCatalogPublication) {
    const auto context = formTestContext();
    const mm8::ClassFormCatalog native(GameTitle::MM8, context, {});
    const auto valid = startingForm(native, "test:starting");
    for (int fault = 0; fault < 9; ++fault) {
        auto form = valid;
        if (fault == 0) form.rules.startingSkills[0] = 0;
        if (fault == 1) form.rules.startingSkills[7] = 2;
        if (fault == 2) form.rules.startingSkills[5] = 0;
        if (fault == 3) form.rules.masteryCaps[12] = 0;
        if (fault == 4) form.rules.effectiveRankCaps[0] = 0;
        if (fault == 5) form.rules.name = "Invalid\ncreation label";
        if (fault == 6) form.rules.startingStats[0].base = 1;
        if (fault == 8) form.rules.name = "Hidden\fcontrol";
        if (fault == 7)
            for (auto &stat : form.rules.startingStats) stat = {10, 10, 2, 1};
        EXPECT_THROW((void)mm8::ClassFormCatalog(GameTitle::MM8, context, std::span(&form, 1)), Exception);
        form.playerCreation = false;
        EXPECT_NO_THROW((void)mm8::ClassFormCatalog(GameTitle::MM8, context, std::span(&form, 1)));
    }
}

UNIT_TEST(MM8ClassForms, StartingAllocationReachabilityIncludesBelowBaseRefundsAndRejectsImpossibleCaps) {
    std::array<mm8::StartingStat, mm8::kStatCount> rules;
    rules.fill({10, 12, 2, 1});
    EXPECT_TRUE(mm8::hasCreationPointAllocation(rules)); // Spend16 on four stats and refund1 on a different stat.
    rules.fill({10, 11, 2, 1});
    EXPECT_FALSE(mm8::hasCreationPointAllocation(rules)); // Even all seven maxima spend only14.
    rules.fill({10, 10, 1, 1});
    EXPECT_FALSE(mm8::hasCreationPointAllocation(rules));
    rules[0] = {10, 25, 1, 1};
    EXPECT_TRUE(mm8::hasCreationPointAllocation(rules));
    rules[0].gain = 0;
    EXPECT_THROW((void)mm8::hasCreationPointAllocation(rules), Exception);
}
