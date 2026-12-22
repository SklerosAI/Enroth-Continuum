#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ClassFormManifest.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "MM8EnhancedMinotaurTestData.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Json/Json.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static mm8::ClassFormNativeContext manifestNativeContext() {
    mm8::ClassFormNativeContext result;
    result.effectiveRankCaps.fill(60);
    for (size_t cls = 0; cls < 16; ++cls) {
        result.names[cls] = "Synthetic native " + std::to_string(cls);
        result.descriptions[cls] = "Synthetic native description";
        result.classes.hpBase[cls] = 10 + cls;
        result.classes.hpPerLevel[cls] = 1 + cls;
        result.classes.spBase[cls] = 20 + cls;
        result.classes.spPerLevel[cls] = 2 + cls;
        result.classes.manaAttribute[cls] = mm8::ManaAttribute::Intellect;
        for (auto &stat : result.classes.startingStats[cls])
            stat = {10, 30, 1, 1};
    }
    return result;
}

static Json templateManifest() {
    return Json::parse(R"({"version":1,"game":"mm8","forms":[{
        "id":"example:dragoon","version":7,"nativeShadow":4,"nativeTemplate":0,"name":"Synthetic Dragoon"}]})");
}

static mm8::ClassFormCatalog parseForms(const Json &source) {
    return mm8::parseClassFormCatalog(Blob::fromString(source.dump()), GameTitle::MM8, manifestNativeContext());
}

static Json fullManifestRules() {
    Json result = {{"hpBase", 11}, {"hpPerLevel", 3}, {"spBase", 0}, {"spPerLevel", 0}, {"manaAttribute", "none"},
        {"trainingFactor", 3}, {"allowedRestrictedArtifacts", Json::array()}, {"resistance65000", Json::array()},
        {"highResistance", "ordinary-rolls"}, {"primaryAttack", "equipped-weapon"}, {"spellAccess", "native-learned-state"}};
    for (const char *stat : {"might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"})
        result["startingStats"][stat] = {{"base", 10}, {"max", 25}, {"cost", 1}, {"gain", 1}};
    result["skills"] = Json::array();
    for (int skill = 0; skill < 39; ++skill)
        result["skills"].push_back({{"skill", skill}, {"starting", 0}, {"masteryCap", 0}, {"effectiveRankCap", 63}});
    for (const char *resistance : {"fire", "air", "water", "earth", "spirit", "mind", "body"})
        result["resistanceAdditions"][resistance] = 0;
    return result;
}

UNIT_TEST(MM8ClassFormManifest, NativeTemplateSuppliesRulesIndependentlyOfWireShadowAndNeverPromotions) {
    const auto catalog = parseForms(templateManifest());
    const auto &form = catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7});
    EXPECT_EQ(form.identity.nativeShadow, 4);
    EXPECT_EQ(form.rules.name, "Synthetic Dragoon");
    EXPECT_TRUE(form.rules.description.empty());
    EXPECT_EQ(form.rules.hpBase, 10); // Template0, not shadow4's14.
    EXPECT_EQ(form.rules.spBase, 20); // Template0, not shadow4's24.
    EXPECT_EQ(form.rules.hpPerLevel, 1);
    EXPECT_NE(form.rules.hpPerLevel, catalog.resolve(4).rules.hpPerLevel);
    ASSERT_EQ(catalog.resolve(0).promotions.size(), 1);
    EXPECT_TRUE(form.promotions.empty()); // Even a native template's promotion is never inherited.
    EXPECT_FALSE(catalog.resolve(4).identity.form);
}

UNIT_TEST(MM8ClassFormManifest, SparseOverridesMaterializeCompleteCheckedRulesAndReplacementLists) {
    auto source = templateManifest();
    source["forms"][0]["rules"] = {
        {"hpBase", 255}, {"hpPerLevel", 9}, {"spBase", 7}, {"spPerLevel", 4}, {"manaAttribute", "personality"},
        {"trainingFactor", 255}, {"startingStats", {{"might", {{"base", 20}}}, {"luck", {{"max", 127}, {"cost", 2}, {"gain", 3}}}}},
        {"skills", Json::array({{{"skill", 0}, {"starting", 2}, {"masteryCap", 4}, {"effectiveRankCap", 63}},
                               {{"skill", 38}, {"masteryCap", 3}}})},
        {"allowedRestrictedArtifacts", {504, 532}}, {"resistanceAdditions", {{"spirit", 65535}, {"body", 19}}},
        {"resistance65000", {"spirit", "body"}}, {"highResistance", "negate-at-65000"},
        {"primaryAttack", "native-dragon-ranged"}, {"spellAccess", "native-learned-state"}
    };
    const auto catalog = parseForms(source);
    const auto &rules = catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules;
    EXPECT_EQ(rules.hpBase, 255);
    EXPECT_EQ(rules.hpPerLevel, 9);
    EXPECT_EQ(rules.spBase, 7);
    EXPECT_EQ(rules.spPerLevel, 4);
    EXPECT_EQ(rules.manaAttribute, mm8::ManaAttribute::Personality);
    EXPECT_EQ(rules.trainingFactor, 255);
    EXPECT_EQ(rules.startingStats[0].base, 20);
    EXPECT_EQ(rules.startingStats[0].max, 30);
    EXPECT_EQ(rules.startingStats[6].max, 127);
    EXPECT_EQ(rules.startingStats[6].cost, 2);
    EXPECT_EQ(rules.startingStats[6].gain, 3);
    EXPECT_EQ(rules.startingSkills[0], 2);
    EXPECT_EQ(rules.masteryCaps[0], 4);
    EXPECT_EQ(rules.effectiveRankCaps[0], 63);
    EXPECT_EQ(rules.masteryCaps[38], 3);
    EXPECT_EQ(rules.effectiveRankCaps[38], 60);
    EXPECT_TRUE(rules.allowedRestrictedArtifacts.front());
    EXPECT_TRUE(rules.allowedRestrictedArtifacts.back());
    EXPECT_EQ(std::ranges::count(rules.allowedRestrictedArtifacts, true), 2);
    EXPECT_EQ(rules.resistanceAdditions[4], 65535);
    EXPECT_EQ(rules.resistanceAdditions[6], 19);
    EXPECT_EQ(rules.resistance65000Mask, (1 << 4) | (1 << 6));
    EXPECT_EQ(rules.highResistance, mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000);
    EXPECT_EQ(rules.primaryAttack, mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED);
}

UNIT_TEST(MM8ClassFormManifest, ExplicitRulesWithoutTemplateCoverEveryRequiredStatSkillAndPolicy) {
    auto source = templateManifest();
    source["forms"][0].erase("nativeTemplate");
    source["forms"][0]["nativeShadow"] = 14;
    source["forms"][0]["rules"] = fullManifestRules();
    const auto catalog = parseForms(source);
    const auto &rules = catalog.resolve(14, mm8::ClassFormRef{"example:dragoon", 7}).rules;
    EXPECT_EQ(rules.hpBase, 11);
    EXPECT_EQ(rules.spBase, 0);
    EXPECT_EQ(rules.trainingFactor, 3);
    EXPECT_EQ(rules.primaryAttack, mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON);
    EXPECT_EQ(rules.effectiveRankCaps[38], 63);
    for (auto it = source["forms"][0]["rules"].begin(); it != source["forms"][0]["rules"].end(); ++it) {
        auto missing = source;
        missing["forms"][0]["rules"].erase(it.key());
        EXPECT_THROW(parseForms(missing), Exception);
    }
    auto missing = source;
    missing["forms"][0]["rules"]["startingStats"].erase("luck");
    EXPECT_THROW(parseForms(missing), Exception);
    missing = source;
    missing["forms"][0]["rules"]["startingStats"]["might"].erase("gain");
    EXPECT_THROW(parseForms(missing), Exception);
    missing = source;
    missing["forms"][0]["rules"]["skills"].erase(38);
    EXPECT_THROW(parseForms(missing), Exception);
    missing = source;
    missing["forms"][0]["rules"]["skills"][38].erase("effectiveRankCap");
    EXPECT_THROW(parseForms(missing), Exception);
    missing = source;
    missing["forms"][0]["rules"]["resistanceAdditions"].erase("body");
    EXPECT_THROW(parseForms(missing), Exception);
}

UNIT_TEST(MM8ClassFormManifest, UnknownFieldsAndJsonTypesNeverBecomeSilentlyIgnoredRules) {
    std::vector<Json> invalid;
    invalid.push_back(templateManifest()); invalid.back()["unknown"] = true;
    invalid.push_back(templateManifest()); invalid.back()["version"] = 2;
    invalid.push_back(templateManifest()); invalid.back()["version"] = true;
    invalid.push_back(templateManifest()); invalid.back()["game"] = "mm7";
    invalid.push_back(templateManifest()); invalid.back()["game"] = 8;
    invalid.push_back(templateManifest()); invalid.back()["forms"] = Json::object();
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["appearance"] = "new-model";
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["name"] = Json::array();
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = nullptr;
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"onAttack", "script"}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"skills", Json::object()}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"startingStats", {{"body", 20}}}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"startingStats", {{"might", {{"bonus", 1}}}}}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"skills", {{{"skill", 1}, {"rank", 3}}}}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"resistanceAdditions", {{"physical", 4}}}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["promotions"] = {{{"nativeShadow", 5}, {"vitals", "preserve-current"}, {"quest", 9}}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0].erase("name");
    invalid.push_back(templateManifest()); invalid.back()["forms"][0].erase("nativeShadow");
    for (const Json &source : invalid)
        EXPECT_THROW(parseForms(source), Exception) << source.dump();
}

UNIT_TEST(MM8ClassFormManifest, NumericAndEnumBoundariesAreCheckedBeforeAnyNarrowing) {
    std::vector<Json> invalid;
    for (const Json &value : std::vector<Json>{-1, 16, 1.0, true, "4", UINT64_MAX}) {
        invalid.push_back(templateManifest()); invalid.back()["forms"][0]["nativeShadow"] = value;
        invalid.push_back(templateManifest()); invalid.back()["forms"][0]["nativeTemplate"] = value;
    }
    for (const Json &value : std::vector<Json>{0, -1, uint64_t{UINT32_MAX} + 1, UINT64_MAX, 1.0}) {
        invalid.push_back(templateManifest()); invalid.back()["forms"][0]["version"] = value;
    }
    const std::vector<Json> badRules = {
        {{"hpBase", 256}}, {{"hpPerLevel", -1}}, {{"spBase", true}}, {{"spPerLevel", 1.5}}, {{"trainingFactor", 0}},
        {{"startingStats", {{"might", {{"base", 128}}}}}}, {{"startingStats", {{"might", {{"base", 31}, {"max", 30}}}}}},
        {{"startingStats", {{"luck", {{"cost", 0}}}}}}, {{"startingStats", {{"luck", {{"gain", 128}}}}}},
        {{"skills", {{{"skill", 39}, {"masteryCap", 1}}}}}, {{"skills", {{{"skill", 0}, {"masteryCap", 5}}}}},
        {{"skills", {{{"skill", 0}, {"starting", 3}}}}}, {{"skills", {{{"skill", 38}, {"effectiveRankCap", 64}}}}},
        {{"resistanceAdditions", {{"spirit", 65536}}}}, {{"resistance65000", {"light"}}}, {{"resistance65000", {1}}},
        {{"allowedRestrictedArtifacts", {503}}}, {{"allowedRestrictedArtifacts", {504, 504}}},
        {{"manaAttribute", "strength"}}, {{"primaryAttack", "scripted"}}, {{"spellAccess", "new-spells"}},
        {{"highResistance", "all-immune"}}
    };
    for (const Json &rules : badRules) {
        invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = rules;
    }
    for (const Json &source : invalid)
        EXPECT_THROW(parseForms(source), Exception) << source.dump();
    auto maximumVersion = templateManifest();
    maximumVersion["forms"][0]["version"] = UINT32_MAX;
    const auto catalog = parseForms(maximumVersion);
    EXPECT_EQ(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", UINT32_MAX}).identity.form->version, UINT32_MAX);
}

UNIT_TEST(MM8ClassFormManifest, DuplicatesAndPromotionGraphFaultsRefuseTheWholeCatalog) {
    std::vector<Json> invalid;
    invalid.push_back(templateManifest()); invalid.back()["forms"].push_back(invalid.back()["forms"][0]);
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["id"] = "mm8:stolen-native-name";
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["id"] = "Bad:form";
    invalid.push_back(templateManifest());
    invalid.back()["forms"][0]["rules"] = {{"skills", Json::array({Json{{"skill", 0}}, Json{{"skill", 0}}})}};
    invalid.push_back(templateManifest()); invalid.back()["forms"][0]["rules"] = {{"resistance65000", {"spirit", "spirit"}}};
    const Json self = {{"nativeShadow", 4}, {"id", "example:dragoon"}, {"version", 7}, {"vitals", "preserve-current"}};
    for (const Json &target : std::vector<Json>{self,
        {{"nativeShadow", 4}, {"id", "example:missing"}, {"version", 7}, {"vitals", "preserve-current"}},
        {{"nativeShadow", 4}, {"id", "example:dragoon"}, {"version", 8}, {"vitals", "preserve-current"}},
        {{"nativeShadow", 5}, {"id", "example:dragoon"}, {"version", 7}, {"vitals", "preserve-current"}},
        {{"nativeShadow", 5}, {"id", "example:missing"}, {"vitals", "preserve-current"}},
        {{"nativeShadow", 5}, {"vitals", "restore-full"}}}) {
        invalid.push_back(templateManifest()); invalid.back()["forms"][0]["promotions"] = Json::array({target});
    }
    invalid.push_back(templateManifest());
    invalid.back()["forms"][0]["promotions"] = Json::array({{{"nativeShadow", 5}, {"vitals", "preserve-current"}},
                                                            {{"nativeShadow", 5}, {"vitals", "preserve-current"}}});
    for (const Json &source : invalid)
        EXPECT_THROW(parseForms(source), Exception) << source.dump();
}

UNIT_TEST(MM8ClassFormManifest, DuplicateObjectKeysMalformedJsonAndBoundsCannotDefaultToNative) {
    const auto native = manifestNativeContext();
    for (const std::string &source : std::vector<std::string>{"", "null", "[]", "{", "{}", "{} trailing",
        R"({"version":1,"version":1,"game":"mm8","forms":[]})",
        R"({"version":1,"\u0076ersion":1,"game":"mm8","forms":[]})",
        R"({"version":1,"game":"mm8","forms":[{"id":"example:a","id":"example:b"}]})",
        std::string(40, '[') + "0" + std::string(40, ']'), std::string(1024 * 1024 + 1, ' ')})
        EXPECT_THROW(mm8::parseClassFormCatalog(Blob::view(source), GameTitle::MM8, native), Exception);
    EXPECT_THROW(mm8::parseClassFormCatalog(Blob::fromString(templateManifest().dump()), GameTitle::MM7, native), Exception);
}

UNIT_TEST(MM8ClassFormManifest, MissingFileIsNativeOnlyWhilePresentInvalidOrDirectoryRefuses) {
    MemoryFileSystem files("synthetic classes");
    const auto native = manifestNativeContext();
    const auto missing = mm8::loadClassFormCatalog(files, GameTitle::MM8, native);
    EXPECT_TRUE(missing.registeredForms().empty());
    for (int cls = 0; cls < 16; ++cls) {
        EXPECT_EQ(missing.resolve(cls).rules.name, native.names[cls]);
        EXPECT_EQ(missing.resolve(cls).rules.hpBase, native.classes.hpBase[cls]);
    }
    files.write(mm8::classFormManifestPath, Blob::fromString(templateManifest().dump()));
    const auto loaded = mm8::loadClassFormCatalog(files, GameTitle::MM8, native);
    EXPECT_EQ(loaded.registeredForms().size(), 1);
    files.write(mm8::classFormManifestPath, Blob::fromString("broken"));
    EXPECT_THROW(mm8::loadClassFormCatalog(files, GameTitle::MM8, native), Exception);
    files.write(mm8::classFormManifestPath, Blob::fromString(std::string(1024 * 1024 + 1, ' ')));
    EXPECT_THROW(mm8::loadClassFormCatalog(files, GameTitle::MM8, native), Exception);
    files.clear();
    files.write("mods/mm8/classes.json/child", Blob::fromString("not a manifest file"));
    EXPECT_THROW(mm8::loadClassFormCatalog(files, GameTitle::MM8, native), Exception);
    EXPECT_THROW(mm8::loadClassFormCatalog(files, GameTitle::MM6, native), Exception);
}

UNIT_TEST(MM8ClassFormManifest, CopiedRulesAndExplicitPromotionTargetsIgnoreManifestInsertionOrder) {
    auto source = templateManifest();
    source["forms"][0]["promotions"] = {{{"nativeShadow", 9}, {"id", "example:master"}, {"version", 2}, {"vitals", "preserve-current"}}};
    source["forms"].push_back({{"id", "example:master"}, {"version", 2}, {"nativeShadow", 9},
        {"nativeTemplate", 1}, {"name", "Synthetic master"}});
    auto native = manifestNativeContext();
    auto catalog = mm8::parseClassFormCatalog(Blob::fromString(source.dump()), GameTitle::MM8, native);
    std::ranges::reverse(source["forms"]);
    const auto reordered = parseForms(source);
    EXPECT_EQ(catalog.registeredForms(), reordered.registeredForms());
    EXPECT_EQ(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).promotions,
              reordered.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).promotions);
    source.clear();
    native.classes.hpBase.fill(99);
    native.names.fill("changed caller buffer");
    const auto &saved = catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7});
    EXPECT_EQ(saved.rules.name, "Synthetic Dragoon");
    EXPECT_EQ(saved.rules.hpBase, 10);
    ASSERT_EQ(saved.promotions.size(), 1);
    EXPECT_EQ(saved.promotions[0].target, (mm8::ClassFormIdentity{9, mm8::ClassFormRef{"example:master", 2}}));
    EXPECT_TRUE(catalog.resolve(9, mm8::ClassFormRef{"example:master", 2}).promotions.empty());
    // All validation precedes assignment to an existing provider value.
    EXPECT_THROW(catalog = mm8::parseClassFormCatalog(Blob::fromString("invalid"), GameTitle::MM8, native), Exception);
    EXPECT_EQ(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.hpBase, 10);
}

UNIT_TEST(MM8ClassFormManifest, TextBoundsAndExplicitTemplateChoiceCannotFallBackToShadowDefaults) {
    auto source = templateManifest();
    source["forms"][0]["name"] = std::string(128, 'a');
    source["forms"][0]["description"] = std::string(4095, 'b');
    const auto catalog = parseForms(source);
    EXPECT_EQ(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.name.size(), 128);
    EXPECT_EQ(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.description.size(), 4095);
    source["forms"][0]["name"] = std::string(129, 'a');
    EXPECT_THROW(parseForms(source), Exception);
    source = templateManifest();
    source["forms"][0]["description"] = std::string(4096, 'b');
    EXPECT_THROW(parseForms(source), Exception);
    source = templateManifest();
    source["forms"][0]["name"] = std::string("A\0B", 3);
    EXPECT_THROW(parseForms(source), Exception);
    source = templateManifest();
    source["forms"][0].erase("nativeTemplate");
    EXPECT_THROW(parseForms(source), Exception); // NativeShadow4 must never become an implicit rules template.
}

UNIT_TEST(MM8ClassFormManifest, StartingFormOptInUsesStrictBooleanAndValidatedResolvedRules) {
    auto source = templateManifest();
    source["forms"][0]["playerCreation"] = true;
    auto rules = fullManifestRules();
    for (auto &skill : rules["skills"])
        skill["masteryCap"] = 4;
    rules["skills"][0]["starting"] = rules["skills"][3]["starting"] = 2;
    rules["skills"][5]["starting"] = rules["skills"][12]["starting"] = 1;
    source["forms"][0]["rules"] = rules;
    const auto catalog = parseForms(source);
    ASSERT_EQ(catalog.playerCreationForms().size(), 1u);
    EXPECT_TRUE(catalog.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).playerCreation);
    for (const Json &bad : {Json(1), Json("true"), Json(nullptr), Json::array()}) {
        source["forms"][0]["playerCreation"] = bad;
        EXPECT_THROW((void)parseForms(source), Exception);
    }
    source["forms"][0]["playerCreation"] = false;
    EXPECT_TRUE(parseForms(source).playerCreationForms().empty());
    source["forms"][0].erase("playerCreation");
    EXPECT_TRUE(parseForms(source).playerCreationForms().empty());
}

UNIT_TEST(MM8ClassFormManifest, SelectedBuiltinsSurviveAbsentFilesAndMergeWithIndependentAuthoredForms) {
    const auto context = enhancedMinotaurTestContext();
    const auto definitions = mm8::enhancedMinotaurForms(context);
    MemoryFileSystem files("enhanced Minotaur classes");
    const auto absent = mm8::loadClassFormCatalog(files, GameTitle::MM8, context, definitions);
    ASSERT_EQ(absent.registeredForms().size(), 4u);
    for (const auto &definition : definitions)
        EXPECT_EQ(absent.resolve(definition.identity.nativeShadow, definition.identity.form).identity, definition.identity);
    auto source = templateManifest();
    source["forms"][0]["id"] = "enroth:unrelated-authored-form";
    files.write(mm8::classFormManifestPath, Blob::fromString(source.dump()));
    const auto merged = mm8::loadClassFormCatalog(files, GameTitle::MM8, context, definitions);
    EXPECT_EQ(merged.registeredForms().size(), 5u);
    EXPECT_EQ(merged.resolve(4, mm8::ClassFormRef{"enroth:unrelated-authored-form", 7}).rules.name, "Synthetic Dragoon");
    EXPECT_EQ(merged.resolve(8, definitions[0].identity.form).rules.masteryCaps[19], 3);
    EXPECT_EQ(merged.resolve(8).rules.masteryCaps, context.classes.masteryCaps[8]);
    const auto disabled = mm8::loadClassFormCatalog(files, GameTitle::MM8, context);
    EXPECT_EQ(disabled.registeredForms().size(), 1u);
    EXPECT_THROW(disabled.resolve(8, definitions[0].identity.form), Exception);
}

UNIT_TEST(MM8ClassFormManifest, ReservedBuiltinDefinitionsCannotBeSpoofedWithTheFeatureEnabledOrDisabled) {
    const auto context = enhancedMinotaurTestContext();
    const auto definitions = mm8::enhancedMinotaurForms(context);
    for (const auto &definition : definitions) {
        auto source = templateManifest();
        source["forms"][0]["id"] = definition.identity.form->id;
        source["forms"][0]["nativeShadow"] = definition.identity.nativeShadow;
        source["forms"][0]["version"] = 99;
        const Blob manifest = Blob::fromString(source.dump());
        EXPECT_THROW(mm8::parseClassFormCatalog(manifest, GameTitle::MM8, context), Exception);
        EXPECT_THROW(mm8::parseClassFormCatalog(manifest, GameTitle::MM8, context, definitions), Exception);
    }
    auto duplicate = definitions;
    duplicate[3].identity = duplicate[0].identity;
    EXPECT_THROW(mm8::ClassFormCatalog(GameTitle::MM8, context, duplicate), Exception);
    EXPECT_FALSE(mm8::isEnhancedMinotaurFormId("enroth:minotaur-light-extra"));
    EXPECT_FALSE(mm8::isEnhancedMinotaurFormId("enroth:unrelated-authored-form"));
}

UNIT_TEST(MM8ClassFormManifest, OptionalManaFloorIsBoundedExplicitAndBackwardCompatible) {
    auto source = templateManifest();
    const auto baseline = parseForms(source);
    EXPECT_EQ(baseline.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.minimumMana, 0);
    source["forms"][0]["rules"] = {{"minimumMana", 5}};
    const auto floored = parseForms(source);
    EXPECT_EQ(floored.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.minimumMana, 5);
    for (const Json &bad : {Json(-1), Json(256), Json(1.5), Json("5"), Json(true)}) {
        source["forms"][0]["rules"]["minimumMana"] = bad;
        EXPECT_THROW(parseForms(source), Exception);
    }
    source["forms"][0]["rules"] = {{"minimumMana", 5}, {"manaAttribute", "none"}};
    EXPECT_THROW(parseForms(source), Exception);
    source["forms"][0].erase("nativeTemplate");
    source["forms"][0]["rules"] = fullManifestRules();
    // Version1 complete definitions written before the optional floor field retain their original zero floor.
    const auto legacy = parseForms(source);
    EXPECT_EQ(legacy.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.minimumMana, 0);
    source["forms"][0]["rules"]["manaAttribute"] = "intellect";
    source["forms"][0]["rules"]["minimumMana"] = 255;
    const auto maximum = parseForms(source);
    EXPECT_EQ(maximum.resolve(4, mm8::ClassFormRef{"example:dragoon", 7}).rules.minimumMana, 255);
}

UNIT_TEST(MM8ClassFormManifest, BuiltinDragoonNamesStayReservedWithProviderDisabledOrEnabled) {
    const auto context = manifestNativeContext();
    const auto definitions = mm8::dragoonForms(context);
    for (bool promoted : {false, true}) {
        auto source = templateManifest();
        source["forms"][0]["id"] = mm8::dragoonClass(promoted).form->id;
        const auto manifest = Blob::fromString(source.dump());
        EXPECT_THROW(mm8::parseClassFormCatalog(manifest, GameTitle::MM8, context), Exception);
        EXPECT_THROW(mm8::parseClassFormCatalog(manifest, GameTitle::MM8, context, definitions), Exception);
    }
}

UNIT_TEST(MM8ClassFormManifest, CompatibleVersionsAreDistinctAndEarlier) {
    // A form lists earlier versions whose saved characters load as the current version. Malformed lists refuse the whole pack.
    auto source = templateManifest();
    source["forms"][0]["compatibleVersions"] = {5, 6};
    const auto catalog = parseForms(source);
    const auto *form = catalog.findRegistered("example:dragoon");
    ASSERT_NE(form, nullptr);
    EXPECT_EQ(form->compatibleVersions, (std::vector<uint32_t>{5, 6}));
    for (uint32_t version : {5u, 6u, 7u})
        EXPECT_TRUE(mm8::acceptsSavedClassFormVersion(*form, version));
    for (uint32_t version : {4u, 8u})
        EXPECT_FALSE(mm8::acceptsSavedClassFormVersion(*form, version));
    EXPECT_EQ(catalog.findRegistered("example:other"), nullptr);
    const auto exact = parseForms(templateManifest());
    EXPECT_TRUE(exact.findRegistered("example:dragoon")->compatibleVersions.empty());
    for (const Json &bad : {Json(5), Json::array({7}), Json::array({8}), Json::array({0}), Json::array({5, 5}), Json::array({"5"})}) {
        source["forms"][0]["compatibleVersions"] = bad;
        EXPECT_THROW(parseForms(source), Exception) << bad.dump();
    }
}
