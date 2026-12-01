#include <algorithm>
#include <array>
#include <string>
#include <span>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8ExtendedCharacterContext recruitContext() {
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
    return {portraits, MM8InventoryContext(std::span<const MM8InventoryItemDefinition>()),
        MM8CharacterPresentationContext(GameTitle::MM8, expressions, frames), MM8BeaconContext(GameTitle::MM8, 20, maps)};
}

static mm8::CustomRecruitRules recruitRules() {
    mm8::CustomRecruitRules rules;
    for (auto &caps : rules.classes.masteryCaps)
        caps.fill(4);
    rules.classes.hpBase.fill(10);
    rules.classes.hpPerLevel.fill(2);
    rules.classes.spBase.fill(5);
    rules.classes.spPerLevel.fill(3);
    rules.classes.manaAttribute.fill(mm8::ManaAttribute::Intellect);
    rules.effectiveSkillCaps.fill(60);
    rules.combat.ageThresholds = {50, 100, 150, 65535};
    for (auto &percent : rules.combat.ageStatPercent)
        percent.fill(100);
    rules.combat.statBonusSteps[0] = {10, 2};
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
    definition.hireCost = 250;
    return definition;
}

static std::string manifest() {
    return R"({"version":1,"game":"mm8","definitions":[{"id":"test:knight","version":3,"name":"Example",
        "nativeClass":4,"portrait":0,"voice":0,"equipment":"none","level":3,"hireCost":250,
        "skills":[{"skill":27,"level":4,"mastery":2},{"skill":28,"level":3,"mastery":1}]}],
        "instances":[{"id":"test:hero","definition":"test:knight","version":3}]})";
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
    auto rules = recruitRules();
    auto definition = recruitDefinition();
    definition.skills[0].value = CombinedSkillValue(63, MASTERY_GRANDMASTER);
    rules.effectiveSkillCaps[27] = 12;
    rules.initialYear = 1230;
    rules.combat.ageStatPercent[3][1] = 50;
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
    auto rules = recruitRules();
    rules.combat.ageStatPercent[3] = {100, 50, 25, 10};
    rules.combat.ageStatPercent[1] = {100, 50, 25, 10};
    rules.combat.statBonusSteps[0] = {10, 2};
    rules.combat.statBonusSteps[1] = {5, 1};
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
    auto rules = recruitRules();
    rules.combat.ageStatPercent[1] = {50, 100, 100, 100}; // Explicit copied rule where intellect improves with age.
    rules.combat.statBonusSteps[0] = {10, 2};
    rules.combat.statBonusSteps[1] = {5, 1};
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
    rules.combat.ageStatPercent[3] = {100, 50, 25, 10};
    const mm8::CustomRecruitCatalog laterInvalid(std::span(&definition, 1), instances, context, rules);
    mm8::validateCustomRecruitNewGame(laterInvalid, context); //36 max at1172.
    EXPECT_THROW(mm8::makeCustomRecruitAtYear(laterInvalid, {"test:hero", "test:knight", 3, 50}, context, 1206), Exception); //34 max.
}
