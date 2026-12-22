#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Valkyrie.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Objects/Item.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Json/Json.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8ExtendedCharacterContext recruitContext(std::span<const MM8InventoryItemDefinition> items = {}) {
    mm8::PortraitRules portraits{};
    for (size_t i = 0; i < portraits.stems.size(); ++i)
        portraits.stems[i] = "synthetic-portrait-" + std::to_string(i);
    portraits.sexes.fill(SEX_MALE);
    const std::array<MM8PresentationExpression, 2> expressions = {{{0, PORTRAIT_INVALID}, {150, PORTRAIT_NORMAL}}};
    const std::array<MM8PresentationTalkFrame, 4> frames = {{
        {21, PORTRAIT_MOUTH_OPEN_A, 40_ticks, 40_ticks}, {22, PORTRAIT_MOUTH_OPEN_O, 16_ticks, 16_ticks},
        {23, PORTRAIT_MOUTH_OPEN_WIDE, 32_ticks, 32_ticks}, {24, PORTRAIT_TALK, 24_ticks, 24_ticks},
    }};
    const std::array<MM8BeaconMapBinding, 1> maps = {{{9, "island.odm", static_cast<MapId>(7)}}};
    return {portraits, MM8InventoryContext(items),
        MM8CharacterPresentationContext(GameTitle::MM8, expressions, frames), MM8BeaconContext(GameTitle::MM8, 20, maps)};
}

static mm8::ClassFormNativeContext recruitNativeContext() {
    mm8::ClassFormNativeContext rules;
    for (auto &caps : rules.classes.masteryCaps)
        caps.fill(4);
    rules.classes.hpBase.fill(10);
    rules.classes.hpPerLevel.fill(2);
    rules.classes.spBase.fill(5);
    rules.classes.spPerLevel.fill(3);
    rules.classes.manaAttribute.fill(mm8::ManaAttribute::Intellect);
    rules.effectiveRankCaps.fill(60);
    rules.combat.ageThresholds = {50, 100, 150, 65535};
    for (auto &percent : rules.combat.ageStatPercent)
        percent.fill(100);
    rules.combat.statBonusSteps[0] = {10, 2};
    for (size_t cls = 0; cls < rules.names.size(); ++cls) {
        rules.names[cls] = "Synthetic native " + std::to_string(cls);
        for (auto &stat : rules.classes.startingStats[cls])
            stat = {10, 30, 1, 1};
    }
    return rules;
}

static mm8::CustomRecruitRules recruitRules(const mm8::ClassFormNativeContext &native = recruitNativeContext()) {
    mm8::CustomRecruitRules rules;
    rules.classForms.emplace(GameTitle::MM8, native, std::span<const mm8::ClassFormDefinition>());
    return rules;
}

static mm8::CustomRecruitDefinition recruitDefinition(std::string id = "test:knight") {
    mm8::CustomRecruitDefinition definition;
    definition.identity = {std::move(id), 3, std::nullopt, std::nullopt};
    definition.name = "Example";
    definition.biography = "An independently authored test recruit.";
    definition.level = 3;
    definition.skills = {{SKILL_BODYBUILDING, CombinedSkillValue(4, MASTERY_EXPERT)},
        {SKILL_MEDITATION, CombinedSkillValue(3, MASTERY_NOVICE)}};
    return definition;
}

static std::string manifest() {
    return R"({"version":1,"game":"mm8","definitions":[{"id":"test:knight","version":3,"name":"Example",
        "nativeClass":4,"portrait":0,"voice":0,"equipment":"none","level":3,
        "skills":[{"skill":27,"level":4,"mastery":2},{"skill":28,"level":3,"mastery":1}]}],
        "instances":[{"id":"test:hero","definition":"test:knight","version":3}]})";
}

static std::string manifestWith(const std::string &key, const Json &value) {
    Json source = Json::parse(manifest());
    source["definitions"][0][key] = value;
    return source.dump();
}

static std::string manifestWithout(const std::string &key) {
    Json source = Json::parse(manifest());
    source["definitions"][0].erase(key);
    return source.dump();
}

static mm8::CustomRecruitDefinition parsedDefinition(const std::string &source, const mm8::CustomRecruitRules &rules = recruitRules()) {
    return mm8::parseCustomRecruitCatalog(Blob::fromString(source), recruitContext(), rules).findDefinition("test:knight").value();
}

UNIT_TEST(MM8CustomRecruits, TypedFactoryCreatesRestedBackedBodyBeyondNativeFifty) {
    const auto context = recruitContext();
    const auto definition = recruitDefinition();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, recruitRules());
    auto body = mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 3, 50}, context);
    ASSERT_TRUE(body.character);
    ASSERT_TRUE(body.backing);
    EXPECT_EQ(body.character->name, "Example");
    EXPECT_EQ(body.character->health, 36);
    EXPECT_EQ(body.character->mana, 29);
    EXPECT_EQ(body.character->mm8RosterReceiptBit, 0);
    EXPECT_EQ(body.character->inventory.size(), 0);
    EXPECT_FALSE(body.backing->firstHirePaid);
    EXPECT_EQ(body.backing->binding.rosterIndex, 50u);
    for (int slot = 0; slot < 126; ++slot) {
        EXPECT_EQ(body.backing->body.rawItem(slot).rawDword(MM8ItemDword::NUMBER), 0);
        EXPECT_EQ(body.backing->body.rawItem(slot).rawByte(MM8ItemByte::MAX_CHARGES), 0);
        EXPECT_EQ(body.backing->body.rawItem(slot).rawByte(MM8ItemByte::PADDING), 0);
    }
    EXPECT_THROW(mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 3, 49}, context), Exception);
    EXPECT_THROW(mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 4, 50}, context), Exception);
    EXPECT_THROW(mm8::makeCustomRecruit(catalog, {"test:other", "test:knight", 3, 50}, context), Exception);
}

UNIT_TEST(MM8CustomRecruits, DefinitionInsertionOrderDoesNotChangeInstancesOrRetainedDefaults) {
    const auto context = recruitContext();
    const auto rules = recruitRules();
    auto first = recruitDefinition("test:first");
    auto second = recruitDefinition("test:second");
    second.name = "Second";
    const std::array instances = {mm8::CustomRecruitInstance{"test:zulu", "test:first", 3},
        mm8::CustomRecruitInstance{"test:alpha", "test:second", 3}};
    const std::array definitions = {first, second};
    const std::array shuffled = {second, first};
    const mm8::CustomRecruitCatalog a(definitions, instances, context, rules);
    const mm8::CustomRecruitCatalog b(shuffled, instances, context, rules);
    EXPECT_EQ(a.instances()[0].instanceId, "test:alpha");
    EXPECT_EQ(b.instances()[0].definitionId, "test:second");
    const auto original = a.initialBody("test:first");
    EXPECT_TRUE(std::ranges::equal(original.bytes(), b.initialBody("test:first").bytes()));
    first.name = "Changed";
    EXPECT_EQ(a.findDefinition("test:first")->name, "Example"); // Catalog owns its external inputs.
}

UNIT_TEST(MM8CustomRecruits, CopiedEffectiveCapsAgeAndOptionalOverridesControlFreshResources) {
    const auto context = recruitContext();
    auto native = recruitNativeContext();
    auto definition = recruitDefinition();
    definition.skills[0].value = CombinedSkillValue(63, MASTERY_GRANDMASTER);
    native.effectiveRankCaps[27] = 12;
    native.combat.ageStatPercent[3][1] = 50;
    auto rules = recruitRules(native);
    rules.initialYear = 1230;
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
    EXPECT_EQ(catalog.initialBody("test:knight").health(), 10 + 2 * (3 + 12 * 5));
    definition.health = 7;
    definition.mana = 0;
    const mm8::CustomRecruitCatalog wounded(std::span(&definition, 1), instances, context, rules);
    EXPECT_EQ(wounded.initialBody("test:knight").health(), 7);
    EXPECT_EQ(wounded.initialBody("test:knight").mana(), 0);
}

UNIT_TEST(MM8CustomRecruits, ExternalManifestUsesActualRelativePathAndExplicitEquipmentCapability) {
    const auto context = recruitContext();
    const auto rules = recruitRules();
    MemoryFileSystem files("custom-recruits");
    EXPECT_TRUE(mm8::loadCustomRecruitCatalog(files, context, rules).instances().empty());
    files.write(mm8::customRecruitManifestPath, Blob::fromString(manifest()));
    const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules);
    ASSERT_EQ(catalog.instances().size(), 1u);
    EXPECT_EQ(catalog.instances()[0].instanceId, "test:hero");
    EXPECT_EQ(catalog.initialBody("test:knight").health(), 36);
    std::string unsupported = manifest();
    unsupported.replace(unsupported.find("\"none\""), 6, "\"items\"");
    EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(unsupported), context, rules), Exception);
    std::string overflow = manifest();
    overflow.replace(overflow.find("\"level\":3"), 9, "\"level\":4294967299");
    EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(overflow), context, rules), Exception);
    files.write(mm8::customRecruitManifestPath, Blob::fromString("{"));
    EXPECT_THROW(mm8::loadCustomRecruitCatalog(files, context, rules), Exception);
}

UNIT_TEST(MM8CustomRecruits, WholeBatchRefusesDuplicateReservedMissingAndLateInvalidDefinitions) {
    const auto context = recruitContext();
    const auto rules = recruitRules();
    const auto good = recruitDefinition();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog retained(std::span(&good, 1), instances, context, rules);
    const std::array duplicate = {good, good};
    EXPECT_THROW(mm8::CustomRecruitCatalog(duplicate, instances, context, rules), Exception);
    auto bad = recruitDefinition("test:late");
    bad.voice = 500;
    const std::array late = {good, bad};
    EXPECT_THROW(mm8::CustomRecruitCatalog(late, instances, context, rules), Exception);
    auto reserved = recruitDefinition("mm8:roster-0");
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&reserved, 1), instances, context, rules), Exception);
    const std::array incompatible = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 4}};
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&good, 1), incompatible, context, rules), Exception);
    EXPECT_EQ(retained.findDefinition("test:knight")->name, "Example");
    EXPECT_EQ(retained.instances().size(), 1u);
}

UNIT_TEST(MM8CustomRecruits, InitialBatchMustFitTheActualDurableExtensionBeforeAdmission) {
    const auto context = recruitContext();
    const auto rules = recruitRules();
    const auto definition = recruitDefinition();
    const std::array one = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog retained(std::span(&definition, 1), one, context, rules);
    std::vector<mm8::CustomRecruitInstance> oversized;
    for (int index = 0; index < 2300; ++index) // Body bytes alone exceed the actual16MiB owner.
        oversized.push_back({"test:hero-" + std::to_string(index), "test:knight", 3});
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&definition, 1), oversized, context, rules), Exception);
    EXPECT_EQ(retained.instances().size(), 1u);
    EXPECT_EQ(retained.initialBody("test:knight").health(), 36);
}

UNIT_TEST(MM8CustomRecruits, ExplicitCurrentYearChangesOnlyNewBodyAgeBasedVitals) {
    const auto context = recruitContext();
    auto native = recruitNativeContext();
    native.combat.ageStatPercent[3] = {100, 50, 25, 10};
    native.combat.ageStatPercent[1] = {100, 50, 25, 10};
    native.combat.statBonusSteps[0] = {10, 2};
    native.combat.statBonusSteps[1] = {5, 1};
    const auto rules = recruitRules(native);
    auto definition = recruitDefinition();
    definition.birthYear = 1156;
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
    const MM8ForkCharacterBinding binding{"test:hero", "test:knight", 3, 50};
    const auto original = mm8::makeCustomRecruit(catalog, binding, context);
    const auto aged = mm8::makeCustomRecruitAtYear(catalog, binding, context, 1206);
    EXPECT_EQ(original.character->health, 36);
    EXPECT_EQ(aged.character->health, 34);
    EXPECT_EQ(original.character->mana, 29);
    EXPECT_EQ(aged.character->mana, 26);
    EXPECT_EQ(catalog.initialBody("test:knight").health(), original.character->health);
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(catalog, binding, context, 1155), Exception);
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(catalog, binding, context, 1171), Exception);
}

UNIT_TEST(MM8CustomRecruits, FutureBirthAndVitalOverridesValidateStructurallyWithoutBecomingEpochProvenance) {
    const auto context = recruitContext();
    auto definition = recruitDefinition();
    definition.birthYear = 1200;
    definition.health = 20;
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, recruitRules());
    EXPECT_THROW(catalog.initialBody("test:knight"), Exception);
    const auto later = mm8::makeCustomRecruitAtYear(catalog, {"test:hero", "test:knight", 3, 50}, context, 1216);
    EXPECT_EQ(later.character->uBirthYear, 1200);
    EXPECT_EQ(later.character->health, 20);
    definition.health = 1000000; // Structurally representable but not valid for this actual admission year.
    const mm8::CustomRecruitCatalog tooWounded(std::span(&definition, 1), instances, context, recruitRules());
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(tooWounded, {"test:hero", "test:knight", 3, 50}, context, 1216), Exception);
}

UNIT_TEST(MM8CustomRecruits, OlderCampaignCanAdmitAnOverrideThatIsIllegalAtTheNewGameEpoch) {
    const auto context = recruitContext();
    auto native = recruitNativeContext();
    native.combat.ageStatPercent[1] = {50, 100, 100, 100}; // Explicit copied rule where intellect improves with age.
    native.combat.statBonusSteps[0] = {10, 2};
    native.combat.statBonusSteps[1] = {5, 1};
    auto rules = recruitRules(native);
    auto definition = recruitDefinition();
    definition.birthYear = 1156;
    definition.mana = 28; // Actual maxima:26 at1172,29 at1206. Structural samples must not reject this override.
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
    EXPECT_THROW(mm8::validateCustomRecruitNewGame(catalog, context), Exception);
    const auto body = mm8::makeCustomRecruitAtYear(catalog, {"test:hero", "test:knight", 3, 50}, context, 1206);
    EXPECT_EQ(body.character->mana, 28);
    definition.mana.reset();
    definition.health = 35;
    native.combat.ageStatPercent[3] = {100, 50, 25, 10};
    rules = recruitRules(native);
    const mm8::CustomRecruitCatalog laterInvalid(std::span(&definition, 1), instances, context, rules);
    mm8::validateCustomRecruitNewGame(laterInvalid, context); //36 max at1172.
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(laterInvalid, {"test:hero", "test:knight", 3, 50}, context, 1206), Exception); //34 max.
}

static mm8::CustomRecruitRules registeredRecruitRules() {
    auto native = recruitNativeContext();
    native.classes.masteryCaps[4][12] = 0; // The wire shadow forbids Fire, while its registered form will allow it.
    native.combat.statBonusSteps[0] = {18, 2};
    native.combat.statBonusSteps[1] = {15, 1};
    native.combat.ageStatPercent[3] = {100, 50, 25, 10};
    native.combat.ageStatPercent[2] = {100, 50, 25, 10};
    const mm8::ClassFormCatalog templates(GameTitle::MM8, native, {});
    mm8::ClassFormDefinition form;
    form.identity = {4, mm8::ClassFormRef{"test:dragoon", 7}};
    form.rules = templates.resolve(4).rules;
    form.rules.name = "Synthetic Dragoon";
    form.rules.hpBase = 20;
    form.rules.hpPerLevel = 7;
    form.rules.spBase = 8;
    form.rules.spPerLevel = 6;
    form.rules.manaAttribute = mm8::ManaAttribute::Personality;
    form.rules.masteryCaps.fill(0);
    for (int skill : {12, 27, 28})
        form.rules.masteryCaps[skill] = 4;
    form.rules.effectiveRankCaps[27] = 3;
    form.rules.effectiveRankCaps[28] = 4;
    form.rules.startingSkills.fill(2); // These creation defaults must NOT grant a recruit learned skills.
    for (auto &stat : form.rules.startingStats)
        stat.base = 25;
    mm8::CustomRecruitRules result;
    result.classForms.emplace(GameTitle::MM8, native, std::array{form});
    return result;
}

static mm8::CustomRecruitDefinition registeredRecruit() {
    auto result = recruitDefinition();
    result.classForm = mm8::ClassFormRef{"test:dragoon", 7};
    result.stats[3] = 18;
    result.stats[2] = 15;
    result.skills = {{SKILL_BODYBUILDING, CombinedSkillValue(10, MASTERY_EXPERT)},
                     {SKILL_MEDITATION, CombinedSkillValue(10, MASTERY_GRANDMASTER)},
                     {SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE)}};
    result.spells = {*mm8::engineSpell(1)};
    return result;
}

UNIT_TEST(MM8CustomRecruits, RegisteredFormUsesOwnGrowthManaAndEffectiveRanksWhileRawShadowStaysNative) {
    const auto context = recruitContext();
    const auto definition = registeredRecruit();
    auto rules = registeredRecruitRules();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
    const auto result = mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 3, 50}, context);
    // HP20+7*(level3+EnduranceBonus2+ExpertBodybuilding(min(10,3)*2))=97.
    // SP8+6*(level3+PersonalityBonus1+GMMeditation(min(10,4)*5))=152.
    EXPECT_EQ(result.character->health, 97);
    EXPECT_EQ(result.character->mana, 152);
    EXPECT_EQ(result.backing->body.health(), 97);
    EXPECT_EQ(result.backing->body.mana(), 152);
    EXPECT_EQ(result.backing->body.classType(), CLASS_MM8_KNIGHT);
    EXPECT_EQ(result.character->classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(result.character->mm8ClassForm, definition.classForm);
    EXPECT_EQ(result.character->getSkillValue(SKILL_BODYBUILDING).level(), 10); // Clamp does not rewrite learned state.
    EXPECT_EQ(result.character->getSkillValue(SKILL_MEDITATION).level(), 10);
    EXPECT_FALSE(result.character->getSkillValue(SKILL_SWORD));
    EXPECT_EQ(result.character->_stats[ATTRIBUTE_MIGHT], 10); // No implicit creation defaults/starter grants.
    EXPECT_TRUE(result.character->knowsSpell(*mm8::engineSpell(1)));
    rules.classForms.reset();
    EXPECT_EQ(catalog.initialBody("test:knight").health(), 97); // The selected catalog was deeply copied.
    EXPECT_EQ(catalog.findDefinition("test:knight")->classForm, definition.classForm);
}

UNIT_TEST(MM8CustomRecruits, NativeSixteenInitialVitalsRemainParityIdenticalWithExplicitNativeIdentity) {
    auto native = recruitNativeContext();
    native.combat.statBonusSteps[0] = {10, 2};
    for (int cls = 0; cls < 16; ++cls) {
        native.classes.hpBase[cls] = 10 + cls;
        native.classes.hpPerLevel[cls] = 1 + cls;
        native.classes.spBase[cls] = 20 + cls;
        native.classes.spPerLevel[cls] = 2 + cls;
        native.classes.manaAttribute[cls] = cls % 3 == 0 ? mm8::ManaAttribute::None :
            cls % 3 == 1 ? mm8::ManaAttribute::Intellect : mm8::ManaAttribute::Personality;
    }
    const auto context = recruitContext();
    const auto rules = recruitRules(native);
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    for (int cls = 0; cls < 16; ++cls) {
        auto definition = recruitDefinition();
        definition.classType = *mm8::engineClass(cls);
        const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
        const auto result = mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 3, 50}, context);
        EXPECT_EQ(result.character->health, 10 + cls + (1 + cls) * (3 + 2 + 4 * 2));
        EXPECT_EQ(result.character->mana, cls % 3 == 0 ? 0 : 20 + cls + (2 + cls) * (3 + 2 + 3));
        EXPECT_EQ(result.character->classType, definition.classType);
        EXPECT_FALSE(result.character->mm8ClassForm);
    }
}

UNIT_TEST(MM8CustomRecruits, RegisteredCapsAndSpellsRefuseByFormRatherThanItsMorePermissiveShadow) {
    const auto context = recruitContext();
    const auto rules = registeredRecruitRules();
    const auto original = registeredRecruit();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const mm8::CustomRecruitCatalog retained(std::span(&original, 1), instances, context, rules);
    auto bad = original;
    bad.skills.push_back({SKILL_SWORD, CombinedSkillValue(1, MASTERY_NOVICE)});
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&bad, 1), instances, context, rules), Exception);
    bad = original;
    bad.spells.push_back(*mm8::engineSpell(12)); // Air is available to the synthetic shadow, not the form.
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&bad, 1), instances, context, rules), Exception);
    bad = original;
    bad.classForm.reset(); // The shadow's Fire cap is0, so this learned Fire skill cannot be initialized.
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&bad, 1), instances, context, rules), Exception);
    for (const mm8::ClassFormRef &ref : std::array{mm8::ClassFormRef{"test:missing", 7}, mm8::ClassFormRef{"test:dragoon", 8}}) {
        bad = original;
        bad.classForm = ref;
        EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&bad, 1), instances, context, rules), Exception);
    }
    bad = original;
    bad.classType = CLASS_MM8_CHAMPION;
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&bad, 1), instances, context, rules), Exception);
    EXPECT_EQ(retained.initialBody("test:knight").health(), 97);
}

UNIT_TEST(MM8CustomRecruits, RegisteredNewBodyYearAndWoundedOverridesRemainSeparateFromStructuralDefaults) {
    const auto context = recruitContext();
    const auto rules = registeredRecruitRules();
    auto definition = registeredRecruit();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    const MM8ForkCharacterBinding binding{"test:hero", "test:knight", 3, 50};
    const mm8::CustomRecruitCatalog catalog(std::span(&definition, 1), instances, context, rules);
    const auto older = mm8::makeCustomRecruitAtYear(catalog, binding, context, 1206);
    EXPECT_EQ(older.character->health, 83);
    EXPECT_EQ(older.character->mana, 146);
    EXPECT_EQ(older.character->mm8ClassForm, definition.classForm);
    EXPECT_EQ(catalog.initialBody("test:knight").health(), 97);
    definition.health = 96;
    definition.mana = 150;
    const mm8::CustomRecruitCatalog wounded(std::span(&definition, 1), instances, context, rules);
    mm8::validateCustomRecruitNewGame(wounded, context);
    EXPECT_EQ(mm8::makeCustomRecruit(wounded, binding, context).character->health, 96);
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(wounded, binding, context, 1206), Exception);
    definition.health = 98;
    const mm8::CustomRecruitCatalog invalidNow(std::span(&definition, 1), instances, context, rules);
    EXPECT_THROW(mm8::validateCustomRecruitNewGame(invalidNow, context), Exception);
    definition.health = 7;
    definition.mana = 0;
    const mm8::CustomRecruitCatalog injured(std::span(&definition, 1), instances, context, rules);
    const auto injuredBody = mm8::makeCustomRecruit(injured, binding, context);
    EXPECT_EQ(injuredBody.character->health, 7);
    EXPECT_EQ(injuredBody.character->mana, 0);
}

UNIT_TEST(MM8CustomRecruits, StrictClassFormManifestAndMissingRulesCannotFallBackToNativeMechanics) {
    const auto context = recruitContext();
    const auto rules = registeredRecruitRules();
    auto source = Json::parse(manifest());
    source["definitions"][0]["skills"] = Json::array();
    source["definitions"][0]["classForm"] = {{"id", "test:dragoon"}, {"version", 7}};
    const auto provider = mm8::parseCustomRecruitCatalog(Blob::fromString(source.dump()), context, rules);
    const auto created = mm8::makeCustomRecruit(provider, {"test:hero", "test:knight", 3, 50}, context);
    EXPECT_EQ(created.character->mm8ClassForm, (std::optional<mm8::ClassFormRef>(mm8::ClassFormRef{"test:dragoon", 7})));
    EXPECT_EQ(created.character->health, 41); // Defaultstats10, no stat bonus or implicit Bodybuilding.
    EXPECT_FALSE(created.character->getSkillValue(SKILL_BODYBUILDING));
    std::vector<Json> invalid;
    for (const Json &value : std::vector<Json>{nullptr, Json::array(), {{"id", "test:dragoon"}},
        {{"id", "test:dragoon"}, {"version", 7}, {"shadow", 4}}, {{"id", "test:dragoon"}, {"version", 0}},
        {{"id", "test:dragoon"}, {"version", 1.0}}, {{"id", "test:dragoon"}, {"version", UINT64_MAX}}}) {
        invalid.push_back(source);
        invalid.back()["definitions"][0]["classForm"] = value;
    }
    for (const Json &bad : invalid)
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(bad.dump()), context, rules), Exception);
    std::string duplicate = source.dump();
    const auto position = duplicate.find("\"version\":7");
    ASSERT_NE(position, std::string::npos);
    duplicate.replace(position, 11, "\"version\":7,\"version\":7");
    EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(duplicate), context, rules), Exception);
    EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(source.dump()), context, recruitRules()), Exception);
    const auto definition = registeredRecruit();
    const std::array instances = {mm8::CustomRecruitInstance{"test:hero", "test:knight", 3}};
    EXPECT_THROW(mm8::CustomRecruitCatalog(std::span(&definition, 1), instances, context, {}), Exception);
    const mm8::CustomRecruitCatalog absent;
    EXPECT_TRUE(absent.instances().empty());
    MemoryFileSystem files("missing class/recruit provider");
    EXPECT_TRUE(mm8::loadCustomRecruitCatalog(files, context, {}).instances().empty());
}

UNIT_TEST(MM8CustomRecruits, PlacementOffersAnUnhiredRecruitAtOneInnOnOneMap) {
    // MM8 opens Inn house 185 from both Dagger Wound and Ravenshore, so a placement names the map as well.
    auto definition = recruitDefinition();
    const mm8::RecruitVenue ravenshore{static_cast<HouseId>(185), "out02.odm"};
    EXPECT_TRUE(mm8::isRecruitOfferedAt(definition, ravenshore));
    EXPECT_TRUE(mm8::isRecruitOfferedAt(definition, {static_cast<HouseId>(185), "out01.odm"}));
    definition.placement = ravenshore;
    EXPECT_TRUE(mm8::isRecruitOfferedAt(definition, ravenshore));
    EXPECT_FALSE(mm8::isRecruitOfferedAt(definition, {static_cast<HouseId>(185), "out01.odm"}));
    EXPECT_FALSE(mm8::isRecruitOfferedAt(definition, {static_cast<HouseId>(186), "out02.odm"}));
    EXPECT_FALSE(mm8::isRecruitOfferedAt(definition, {}));
}

UNIT_TEST(MM8CustomRecruits, ManifestPlacementNeedsAHouseAndALowercaseMap) {
    // A recruits.json placement is copied into the definition, and an incomplete one refuses the whole file.
    const auto context = recruitContext();
    const auto rules = recruitRules();
    Json source = Json::parse(manifest());
    source["definitions"][0]["placement"] = {{"house", 185}, {"map", "out02.odm"}};
    const auto catalog = mm8::parseCustomRecruitCatalog(Blob::fromString(source.dump()), context, rules);
    const auto definition = catalog.findDefinition("test:knight");
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->placement, (std::optional<mm8::RecruitVenue>(mm8::RecruitVenue{static_cast<HouseId>(185), "out02.odm"})));
    for (const Json &bad : std::vector<Json>{{{"house", 185}}, {{"map", "out02.odm"}}, {{"house", 0}, {"map", "out02.odm"}},
         {{"house", 185}, {"map", "Out02.odm"}}, {{"house", 185}, {"map", ""}}, {{"house", 185}, {"map", "out02.odm"}, {"floor", 1}}}) {
        Json invalid = source;
        invalid["definitions"][0]["placement"] = bad;
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(invalid.dump()), context, rules), Exception) << bad.dump();
    }
}

UNIT_TEST(MM8CustomRecruits, ValkyrieIsAFreeLevelFiveDragoonPlacedAtRavenshore) {
    // Valkyrie is a free level 5 Dragoon who is offered only at the Ravenshore Inn.
    const auto context = recruitContext();
    const auto native = recruitNativeContext();
    mm8::CustomRecruitRules rules;
    rules.classForms.emplace(GameTitle::MM8, native, mm8::dragoonForms(native));
    const auto builtins = mm8::valkyrieRecruit();
    ASSERT_EQ(builtins.definitions.size(), 1u);
    ASSERT_EQ(builtins.instances.size(), 1u);
    const auto &definition = builtins.definitions[0];
    EXPECT_EQ(definition.identity.id, mm8::valkyrieDefinitionId);
    EXPECT_EQ(builtins.instances[0].instanceId, mm8::valkyrieInstanceId);
    EXPECT_EQ(definition.name, "Valkyrie");
    EXPECT_FALSE(definition.requiredQuestBit);
    EXPECT_EQ(definition.placement, (std::optional<mm8::RecruitVenue>(mm8::RecruitVenue{static_cast<HouseId>(185), "out02.odm"})));
    MemoryFileSystem files("valkyrie");
    const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules, builtins);
    ASSERT_EQ(catalog.instances().size(), 1u);
    const auto created = mm8::makeCustomRecruit(catalog, {std::string(mm8::valkyrieInstanceId), std::string(mm8::valkyrieDefinitionId), 1, 50}, context);
    const Character &valkyrie = *created.character;
    EXPECT_EQ(valkyrie.name, "Valkyrie");
    EXPECT_EQ(valkyrie.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(valkyrie.mm8ClassForm, mm8::dragoonClass(false).form);
    EXPECT_EQ(valkyrie.uLevel, 5);
    EXPECT_EQ(valkyrie.uCurrentFace, 3);
    EXPECT_EQ(valkyrie.uVoiceID, 3);
    EXPECT_EQ(valkyrie.inventory.size(), 0);
    for (int native = 0; native < mm8::kSkillCount; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        const bool learned = skill == SKILL_SPEAR || skill == SKILL_AIR || skill == SKILL_PLATE || skill == SKILL_WATER;
        EXPECT_EQ(valkyrie.getSkillValue(skill), learned ? CombinedSkillValue::novice() : CombinedSkillValue::none()) << native;
    }
    EXPECT_FALSE(valkyrie.getSkillValue(SKILL_LIGHT));
}

UNIT_TEST(MM8CustomRecruits, ManifestCannotUseTheBuiltinNamespaceOrCollideWithBuiltins) {
    // recruits.json may not define or instance an `enroth` recruit, so it can never shadow Valkyrie.
    const auto context = recruitContext();
    const auto native = recruitNativeContext();
    mm8::CustomRecruitRules rules;
    rules.classForms.emplace(GameTitle::MM8, native, mm8::dragoonForms(native));
    std::string definition = manifest();
    for (size_t at = definition.find("test:knight"); at != std::string::npos; at = definition.find("test:knight"))
        definition.replace(at, 11, "enroth:knight");
    std::string instance = manifest();
    instance.replace(instance.find("test:hero"), 9, "enroth:hero");
    for (const std::string &reserved : {definition, instance})
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(reserved), context, rules), Exception) << reserved;
    MemoryFileSystem files("valkyrie-and-manifest");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(manifest()));
    const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules, mm8::valkyrieRecruit());
    ASSERT_EQ(catalog.instances().size(), 2u);
    EXPECT_EQ(catalog.instances()[0].instanceId, mm8::valkyrieInstanceId); // `enroth:` sorts before `test:`.
    EXPECT_EQ(catalog.instances()[1].instanceId, "test:hero");
    EXPECT_TRUE(mm8::isBuiltinRecruitId(mm8::valkyrieInstanceId));
    EXPECT_FALSE(mm8::isBuiltinRecruitId("test:hero"));
}

UNIT_TEST(MM8CustomRecruits, ManifestDragoonIsLeftOutWhileTheDragoonOptionIsOff) {
    // A recruits.json Dragoon made startup refuse the whole recruit catalog while the Dragoon option was off.
    const auto context = recruitContext();
    const auto native = recruitNativeContext();
    const auto forms = mm8::dragoonForms(native);
    std::string dragoon = manifest();
    dragoon.replace(dragoon.find("\"nativeClass\":4"), 15, R"("nativeClass":4,"classForm":{"id":"enroth:dragoon","version":1})");
    MemoryFileSystem files("dragoon-manifest");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(dragoon));
    for (bool option : {false, true}) {
        SCOPED_TRACE(option);
        mm8::CustomRecruitRules rules;
        rules.classForms.emplace(GameTitle::MM8, native, option ? std::span<const mm8::ClassFormDefinition>(forms) : std::span<const mm8::ClassFormDefinition>());
        const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules);
        EXPECT_EQ(catalog.instances().size(), option ? 1u : 0u);
        EXPECT_EQ(catalog.findDefinition("test:knight").has_value(), option);
    }
    mm8::CustomRecruitRules rules;
    rules.classForms.emplace(GameTitle::MM8, native, forms);
    dragoon.replace(dragoon.find("\"version\":1}"), 12, R"("version":2})");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(dragoon));
    EXPECT_THROW(mm8::loadCustomRecruitCatalog(files, context, rules), Exception); // A form version the option doesn't provide still refuses.
}

UNIT_TEST(MM8CustomRecruits, ManifestMinotaurFormIsLeftOutWhileEnhancedMinotaurIsOff) {
    // A recruits.json enhanced Minotaur made startup refuse the whole recruit catalog while enhanced Minotaur was off.
    const auto context = recruitContext();
    auto native = recruitNativeContext();
    native.classes.startingSkills[4][3] = 2; // Enhanced Minotaur starting forms need two given skills in the native Minotaur row.
    native.classes.startingSkills[4][9] = 2;
    const auto forms = mm8::enhancedMinotaurForms(native);
    for (const auto &form : forms) {
        SCOPED_TRACE(form.identity.form->id);
        Json source = Json::parse(manifest());
        Json minotaur = source["definitions"][0];
        minotaur["id"] = "test:minotaur";
        minotaur["nativeClass"] = form.identity.nativeShadow;
        minotaur["classForm"] = Json{{"id", form.identity.form->id}, {"version", form.identity.form->version}};
        source["definitions"].push_back(minotaur);
        source["instances"].push_back(Json{{"id", "test:bull"}, {"definition", "test:minotaur"}, {"version", 3}});
        MemoryFileSystem files("minotaur-manifest");
        files.write(mm8::customRecruitManifestPath, Blob::fromString(source.dump()));
        for (bool option : {false, true}) {
            SCOPED_TRACE(option);
            mm8::CustomRecruitRules rules;
            rules.classForms.emplace(GameTitle::MM8, native, option ? std::span<const mm8::ClassFormDefinition>(forms) : std::span<const mm8::ClassFormDefinition>());
            const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules);
            std::vector<std::string> instances;
            for (const auto &instance : catalog.instances())
                instances.push_back(instance.instanceId);
            EXPECT_EQ(instances, (option ? std::vector<std::string>{"test:bull", "test:hero"} : std::vector<std::string>{"test:hero"}));
            EXPECT_TRUE(catalog.findDefinition("test:knight"));
            EXPECT_EQ(catalog.findDefinition("test:minotaur").has_value(), option);
        }
        mm8::CustomRecruitRules rules;
        rules.classForms.emplace(GameTitle::MM8, native, forms);
        source["definitions"][1]["classForm"]["version"] = 2;
        files.write(mm8::customRecruitManifestPath, Blob::fromString(source.dump()));
        EXPECT_THROW(mm8::loadCustomRecruitCatalog(files, context, rules), Exception);
    }
}

UNIT_TEST(MM8CustomRecruits, NativeMinotaurDefinitionTakesTheEnhancedDefaultPath) {
    // A recruits.json native Minotaur got native Minotaur SP and skill limits while Enhanced Minotaur was on.
    const auto context = recruitContext();
    auto native = recruitNativeContext();
    native.classes.startingSkills[4][3] = 2; // Enhanced Minotaur starting forms need two given skills in the native Minotaur row.
    native.classes.startingSkills[4][9] = 2;
    native.classes.manaAttribute[8] = mm8::ManaAttribute::None;
    native.classes.manaAttribute[9] = mm8::ManaAttribute::None;
    const auto forms = mm8::enhancedMinotaurForms(native);
    const std::array instances = {mm8::CustomRecruitInstance{"test:bull", "test:minotaur", 3}};
    const MM8ForkCharacterBinding binding{"test:bull", "test:minotaur", 3, 50};
    for (const auto path : {mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
        for (bool promoted : {false, true}) {
            SCOPED_TRACE(std::to_string(static_cast<int>(path)) + (promoted ? " lord" : " base"));
            mm8::CustomRecruitRules rules;
            rules.classForms.emplace(GameTitle::MM8, native, forms);
            auto authored = recruitDefinition("test:minotaur");
            authored.classType = promoted ? CLASS_MM8_MINOTAUR_LORD : CLASS_MM8_MINOTAUR;
            auto named = authored;
            named.classForm = mm8::enhancedMinotaurClass(path, promoted).form;
            const mm8::CustomRecruitCatalog nativeCatalog(std::span(&authored, 1), instances, context, rules);
            const mm8::CustomRecruitCatalog namedCatalog(std::span(&named, 1), instances, context, rules);
            rules.enhancedMinotaurDefaultPath = path;
            const mm8::CustomRecruitCatalog defaultCatalog(std::span(&authored, 1), instances, context, rules);
            EXPECT_FALSE(nativeCatalog.findDefinition("test:minotaur")->classForm);
            EXPECT_EQ(defaultCatalog.findDefinition("test:minotaur")->classForm, named.classForm);
            const auto nativeBody = mm8::makeCustomRecruit(nativeCatalog, binding, context);
            const auto namedBody = mm8::makeCustomRecruit(namedCatalog, binding, context);
            const auto defaultBody = mm8::makeCustomRecruit(defaultCatalog, binding, context);
            EXPECT_EQ(defaultBody.character->mm8ClassForm, named.classForm);
            EXPECT_EQ(defaultBody.character->health, namedBody.character->health);
            EXPECT_EQ(defaultBody.character->mana, namedBody.character->mana);
            EXPECT_EQ(defaultBody.backing->body.mana(), namedBody.backing->body.mana());
            EXPECT_LT(nativeBody.character->mana, defaultBody.character->mana);
        }
    }
}

UNIT_TEST(MM8CustomRecruits, RecruitLookComesFromTheSelectedPackAndFallsBackToItsNativeFace) {
    // A recruit's registered look is rebuilt from the providers, so missing art leaves the native face, never a refusal.
    const auto context = recruitContext();
    auto rules = recruitRules();
    rules.appearances = mm8test::appearances();
    const auto choice = mm8test::appearanceChoice();
    auto present = recruitDefinition("test:present");
    present.portrait = present.voice = 4; // The synthetic pack registers its first look on native face 4.
    present.appearance = choice.appearance;
    auto wrongFace = recruitDefinition("test:wrong-face");
    wrongFace.appearance = choice.appearance;
    auto missing = recruitDefinition("test:missing");
    missing.portrait = missing.voice = 4;
    missing.appearance = mm8::AppearanceRef{"test:absent", 1};
    const std::array definitions = {present, wrongFace, missing};
    const std::array instances = {mm8::CustomRecruitInstance{"test:a", "test:present", 3},
        mm8::CustomRecruitInstance{"test:b", "test:wrong-face", 3}, mm8::CustomRecruitInstance{"test:c", "test:missing", 3}};
    const mm8::CustomRecruitCatalog catalog(definitions, instances, context, rules);
    EXPECT_EQ(catalog.recruitAppearance("test:present"), (std::optional<mm8::RecruitAppearance>(mm8::RecruitAppearance{4, choice})));
    EXPECT_FALSE(catalog.recruitAppearance("test:wrong-face"));
    EXPECT_FALSE(catalog.recruitAppearance("test:missing"));
    auto created = mm8::makeCustomRecruit(catalog, {"test:a", "test:present", 3, 50}, context);
    Character &recruit = *created.character;
    EXPECT_FALSE(recruit.mm8Appearance); // The look is derived, so the saved appearance owner stays empty.
    EXPECT_EQ(recruit.mm8DisplayedAppearance(), choice);
    recruit.uCurrentFace = 5;
    EXPECT_FALSE(recruit.mm8DisplayedAppearance());
    recruit.uCurrentFace = 4;
    recruit.mm8Appearance = mm8test::appearanceChoice(true);
    EXPECT_EQ(recruit.mm8DisplayedAppearance(), mm8test::appearanceChoice(true));
    EXPECT_FALSE(mm8::makeCustomRecruit(catalog, {"test:c", "test:missing", 3, 52}, context).character->mm8DisplayedAppearance());
    const mm8::CustomRecruitCatalog noPack(definitions, instances, context, recruitRules());
    EXPECT_FALSE(noPack.recruitAppearance("test:present"));
}

UNIT_TEST(MM8CustomRecruits, ManifestAppearanceNeedsAStableVersionedId) {
    // recruits.json can name a registered look for its portrait face, with the usual strict keys.
    const auto context = recruitContext();
    const auto rules = recruitRules();
    Json source = Json::parse(manifest());
    source["definitions"][0]["appearance"] = {{"id", "test:look"}, {"version", 2}};
    const auto definition = mm8::parseCustomRecruitCatalog(Blob::fromString(source.dump()), context, rules).findDefinition("test:knight");
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->appearance, (std::optional<mm8::AppearanceRef>(mm8::AppearanceRef{"test:look", 2})));
    for (const Json &bad : std::vector<Json>{{{"id", "test:look"}}, {{"id", "test:look"}, {"version", 0}}, {{"id", "Look"}, {"version", 1}},
         {{"id", "test:look"}, {"version", 1}, {"model", "test:rig"}}}) {
        Json invalid = source;
        invalid["definitions"][0]["appearance"] = bad;
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(invalid.dump()), context, rules), Exception) << bad.dump();
    }
}

UNIT_TEST(MM8CustomRecruits, ManifestCompatibleVersionsAreDistinctAndEarlier) {
    // recruits.json can list the earlier versions of a definition whose saved characters still load.
    const auto context = recruitContext();
    const auto rules = recruitRules();
    Json source = Json::parse(manifest());
    source["definitions"][0]["compatibleVersions"] = {1, 2};
    const auto definition = mm8::parseCustomRecruitCatalog(Blob::fromString(source.dump()), context, rules).findDefinition("test:knight");
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->compatibleVersions, (std::vector<uint32_t>{1, 2}));
    EXPECT_TRUE(mm8::acceptsSavedRecruitVersion(*definition, 1));
    EXPECT_TRUE(mm8::acceptsSavedRecruitVersion(*definition, 2));
    EXPECT_TRUE(mm8::acceptsSavedRecruitVersion(*definition, 3));
    EXPECT_FALSE(mm8::acceptsSavedRecruitVersion(*definition, 4));
    for (const Json &bad : std::vector<Json>{Json(1), Json::array({0}), Json::array({3}), Json::array({4}), Json::array({1, 1}), Json::array({"1"})}) {
        Json invalid = source;
        invalid["definitions"][0]["compatibleVersions"] = bad;
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(invalid.dump()), context, rules), Exception) << bad.dump();
    }
}

UNIT_TEST(MM8CustomRecruits, ManifestQuestBitStaysInsideItsDomain) {
    // A recruits.json quest bit names one of the 512 party quest bits. Anything else refuses the whole file.
    const auto context = recruitContext();
    const auto rules = recruitRules();
    for (int bit : {1, 512})
        EXPECT_EQ(parsedDefinition(manifestWith("requiredQuestBit", bit)).requiredQuestBit, std::optional<int>(bit));
    for (const Json &bad : std::vector<Json>{0, 513, -1, "8"})
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(manifestWith("requiredQuestBit", bad)), context, rules), Exception) << bad.dump();
}

UNIT_TEST(MM8CustomRecruits, ManifestHireCostIsIgnored) {
    // Recruits join for free. A hiring fee in an older recruits.json still loads, and the recruit is the same as without it.
    const auto free = mm8::parseCustomRecruitCatalog(Blob::fromString(manifest()), recruitContext(), recruitRules()).initialBody("test:knight");
    for (const Json &fee : std::vector<Json>{50, 0, -1, 2.5, "50"}) {
        const auto catalog = mm8::parseCustomRecruitCatalog(Blob::fromString(manifestWith("hireCost", fee)), recruitContext(), recruitRules());
        EXPECT_TRUE(std::ranges::equal(catalog.initialBody("test:knight").bytes(), free.bytes())) << fee.dump();
    }
}

UNIT_TEST(MM8CustomRecruits, ManifestNameAndBiographyFitTheirNativeFields) {
    // A name is nonempty and shorter than the native 32-byte field, and a biography is shorter than its 650-byte field.
    EXPECT_EQ(parsedDefinition(manifestWith("name", std::string(31, 'n'))).name, std::string(31, 'n'));
    EXPECT_EQ(parsedDefinition(manifestWith("biography", std::string(649, 'b'))).biography, std::string(649, 'b'));
    EXPECT_EQ(parsedDefinition(manifest()).biography, "");
    for (const Json &bad : std::vector<Json>{"", std::string(32, 'n'), std::string("Ex\0ample", 8), 7, nullptr})
        EXPECT_THROW(parsedDefinition(manifestWith("name", bad)), Exception) << bad.dump();
    EXPECT_THROW(parsedDefinition(manifestWithout("name")), Exception);
    for (const Json &bad : std::vector<Json>{std::string(650, 'b'), std::string("Bio\0graphy", 10), 7, nullptr})
        EXPECT_THROW(parsedDefinition(manifestWith("biography", bad)), Exception) << bad.dump();
}

UNIT_TEST(MM8CustomRecruits, ManifestNameIsOneThatPartyCreationAccepts) {
    // A recruit name could carry bytes that MM8 party creation never takes: control characters, which the font reads as
    // line breaks, tabs, alignment and colors, and bytes above 126. Creation takes the printable ASCII from space to tilde.
    for (std::string_view good : {"Sir Ari-2", " ~!"})
        EXPECT_EQ(parsedDefinition(manifestWith("name", std::string(good))).name, good);
    for (std::string_view bad : {"Ari\nII", "Ari\tII", "Ari\rII", "\f00255Ari", "Ari\x7F", "Ar\xC3\xA9", "Ari \xE2\x80\x94 II"})
        EXPECT_THROW(parsedDefinition(manifestWith("name", std::string(bad))), Exception) << Json(std::string(bad)).dump();
}

UNIT_TEST(MM8CustomRecruits, ExperienceBelowTheLevelIsRaisedToIt) {
    // A recruit could start with less experience than training to their level needs. They get that amount instead.
    EXPECT_EQ(parsedDefinition(manifest()).experience, 3000);
    EXPECT_EQ(parsedDefinition(manifestWith("experience", 2999)).experience, 3000);
    EXPECT_EQ(parsedDefinition(manifestWith("experience", 5000)).experience, 5000);
    EXPECT_EQ(parsedDefinition(manifestWith("level", 1)).experience, 0);
    EXPECT_EQ(parsedDefinition(manifestWith("level", 5)).experience, 10000);
    const auto catalog = mm8::parseCustomRecruitCatalog(Blob::fromString(manifestWith("experience", 10)), recruitContext(), recruitRules());
    EXPECT_EQ(catalog.initialBody("test:knight").experience(), 3000);
}

UNIT_TEST(MM8CustomRecruits, ManifestClassLevelAndProgressionFitTheNativeRecord) {
    // A recruit names one of the sixteen native classes and a level from 1 to the native signed16 limit. Experience
    // and skill points are nonnegative and fit the runtime character.
    EXPECT_EQ(parsedDefinition(manifestWith("nativeClass", 0)).classType, *mm8::engineClass(0));
    EXPECT_EQ(parsedDefinition(manifestWith("nativeClass", 15)).classType, *mm8::engineClass(15));
    EXPECT_EQ(parsedDefinition(manifestWith("level", 32767)).level, 32767);
    EXPECT_EQ(parsedDefinition(manifestWith("skillPoints", INT32_MAX)).skillPoints, uint32_t{INT32_MAX});
    for (const Json &bad : std::vector<Json>{-1, 16, "4", 4.5, nullptr})
        EXPECT_THROW(parsedDefinition(manifestWith("nativeClass", bad)), Exception) << bad.dump();
    EXPECT_THROW(parsedDefinition(manifestWithout("nativeClass")), Exception);
    for (const Json &bad : std::vector<Json>{0, -1, 32768, "3"})
        EXPECT_THROW(parsedDefinition(manifestWith("level", bad)), Exception) << bad.dump();
    EXPECT_THROW(parsedDefinition(manifestWith("experience", -1)), Exception);
    for (const Json &bad : std::vector<Json>{-1, int64_t{INT32_MAX} + 1})
        EXPECT_THROW(parsedDefinition(manifestWith("skillPoints", bad)), Exception) << bad.dump();
}

UNIT_TEST(MM8CustomRecruits, ManifestStatsAreSevenNativeSigned16Values) {
    // Initial stats are seven values in native order, each from 0 to the native signed16 limit.
    EXPECT_EQ(parsedDefinition(manifestWith("stats", Json::array({0, 1, 2, 3, 4, 5, 32767}))).stats, (std::array<int, 7>{0, 1, 2, 3, 4, 5, 32767}));
    for (const Json &bad : std::vector<Json>{Json::array({10, 10, 10, 10, 10, 10}), Json::array({10, 10, 10, 10, 10, 10, 10, 10}),
         Json::array({10, 10, 10, -1, 10, 10, 10}), Json::array({10, 10, 10, 10, 10, 10, 32768}), Json::array({10, 10, 10, 10, 10, 10, "10"}), 10})
        EXPECT_THROW(parsedDefinition(manifestWith("stats", bad)), Exception) << bad.dump();
}

UNIT_TEST(MM8CustomRecruits, ManifestSkillsAreNativeRanksAndMasteriesTheClassCanReach) {
    // A learned skill is a native skill, listed once, at rank 1 to 63 and a mastery its class can reach.
    auto native = recruitNativeContext();
    native.classes.masteryCaps[4][12] = 0; // The manifest's class 4 can't learn Fire.
    native.classes.masteryCaps[4][13] = 2; // It reaches Expert Air and no higher.
    const auto rules = recruitRules(native);
    const auto definition = parsedDefinition(manifestWith("skills", Json::parse(R"([{"skill":13,"level":63,"mastery":2}])")), rules);
    ASSERT_EQ(definition.skills.size(), 1u);
    EXPECT_EQ(definition.skills[0].skill, SKILL_AIR);
    EXPECT_EQ(definition.skills[0].value, CombinedSkillValue(63, MASTERY_EXPERT));
    for (std::string_view bad : {
         R"([{"skill":-1,"level":1,"mastery":1}])", R"([{"skill":39,"level":1,"mastery":1}])",
         R"([{"skill":13,"level":0,"mastery":1}])", R"([{"skill":13,"level":64,"mastery":1}])",
         R"([{"skill":13,"level":1,"mastery":0}])", R"([{"skill":13,"level":1,"mastery":5}])",
         R"([{"skill":13,"level":1,"mastery":1},{"skill":13,"level":2,"mastery":1}])",
         R"([{"skill":13,"level":1}])", R"([{"skill":13,"level":1,"mastery":1,"bonus":1}])",
         R"([{"skill":12,"level":1,"mastery":1}])", R"([{"skill":13,"level":7,"mastery":3}])", R"({"skill":13,"level":1,"mastery":1})"})
        EXPECT_THROW(parsedDefinition(manifestWith("skills", Json::parse(std::string(bad))), rules), Exception) << bad;
}

UNIT_TEST(MM8CustomRecruits, ManifestSpellNeedsItsSchoolAtTheMasteryTheSpellNeeds) {
    // A recruit could start knowing a spell of a school they hadn't learned, or above their mastery in it, which no
    // spellbook or racial training teaches.
    const auto magic = [](std::string_view skills, const Json &spells) {
        Json source = Json::parse(manifest());
        source["definitions"][0]["skills"] = Json::parse(std::string(skills));
        source["definitions"][0]["spells"] = spells;
        return source.dump();
    };
    const std::string_view expertFireAndDarkElf = R"([{"skill":12,"level":4,"mastery":2},{"skill":21,"level":4,"mastery":2}])";
    EXPECT_EQ(parsedDefinition(magic(expertFireAndDarkElf, Json::array({1, 5, 100, 101}))).spells,
              (std::vector<SpellId>{*mm8::engineSpell(1), *mm8::engineSpell(5), *mm8::engineSpell(100), *mm8::engineSpell(101)}));
    const std::string_view noviceFireAndDarkElf = R"([{"skill":12,"level":4,"mastery":1},{"skill":21,"level":4,"mastery":1}])";
    EXPECT_EQ(parsedDefinition(magic(noviceFireAndDarkElf, Json::array({4, 100}))).spells,
              (std::vector<SpellId>{*mm8::engineSpell(4), *mm8::engineSpell(100)}));
    const std::vector<std::pair<std::string_view, Json>> invalid = {
        {"[]", Json::array({1})}, // No Fire.
        {noviceFireAndDarkElf, Json::array({5})}, // The Fire school's fifth spell needs Expert.
        {noviceFireAndDarkElf, Json::array({101})}, // The second Dark Elf ability needs Expert.
        {expertFireAndDarkElf, Json::array({12})}, // An Air spell.
        {expertFireAndDarkElf, Json::array({104})}, // MM8 leaves the Dark Elf school's fifth slot unused.
        {expertFireAndDarkElf, Json::array({0})}, {expertFireAndDarkElf, Json::array({133})},
        {expertFireAndDarkElf, Json::array({1, 1})}, {expertFireAndDarkElf, Json::array({"1"})}, {expertFireAndDarkElf, 1},
    };
    for (const auto &[skills, spells] : invalid)
        EXPECT_THROW(parsedDefinition(magic(skills, spells)), Exception) << skills << " " << spells.dump();
}

UNIT_TEST(MM8CustomRecruits, ManifestEquipmentIsNoneOrAKitOfExistingItems) {
    // A recruit's equipment is "none" or a list of item numbers. Each listed item joins identified in the pack, in the
    // listed order, also one the class can't use.
    const ItemId sword = static_cast<ItemId>(1);
    const ItemId armor = static_cast<ItemId>(2);
    const ItemId gem = static_cast<ItemId>(3);
    const std::array items = {MM8InventoryItemDefinition{{sword, ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 5)},
                              MM8InventoryItemDefinition{{armor, ITEM_TYPE_ARMOUR}, Sizei(2, 3)},
                              MM8InventoryItemDefinition{{gem, ITEM_TYPE_GEM}, Sizei(1, 1)}};
    const auto context = recruitContext(items);
    auto native = recruitNativeContext();
    native.classes.masteryCaps[4][1] = 0; // The manifest's class 4 can't learn Sword.
    const auto rules = recruitRules(native);
    const auto pack = [&](const Json &equipment) {
        const auto catalog = mm8::parseCustomRecruitCatalog(Blob::fromString(manifestWith("equipment", equipment)), context, rules);
        std::vector<std::tuple<ItemId, bool, InventoryZone>> result;
        for (const auto entry : mm8::makeCustomRecruit(catalog, {"test:hero", "test:knight", 3, 50}, context).character->inventory.entries())
            result.emplace_back(entry->itemId, entry->IsIdentified(), entry.zone());
        return result;
    };
    using Pack = std::vector<std::tuple<ItemId, bool, InventoryZone>>;
    EXPECT_EQ(pack("none"), Pack());
    EXPECT_EQ(pack(Json::array()), Pack());
    EXPECT_EQ(pack(Json::array({1, 2, 1})), (Pack{{sword, true, INVENTORY_ZONE_GRID}, {armor, true, INVENTORY_ZONE_GRID}, {sword, true, INVENTORY_ZONE_GRID}}));
    EXPECT_EQ(pack(Json(std::vector<int>(126, 3))).size(), 126u);
    EXPECT_THROW(parsedDefinition(manifestWithout("equipment")), Exception);
    for (const Json &bad : std::vector<Json>{"None", "items", "", Json::array({4}), Json::array({0}), Json::array({-1}), Json::array({"1"}),
         Json::array({1.5}), Json::array({Json::object({{"item", 1}})}), Json(std::vector<int>(127, 3)), Json::object({{"item", 1}}), nullptr, 0})
        EXPECT_THROW(mm8::parseCustomRecruitCatalog(Blob::fromString(manifestWith("equipment", bad)), context, rules), Exception) << bad.dump();
}
