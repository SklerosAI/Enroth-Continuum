#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8ClassFormManifest.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8PromotionManifest.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/Tests/MM8SessionResourceTestData.h"
#include "Engine/MM8/Tests/MM8PromotionQuestTestData.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Json/Json.h"
#include "Library/Image/Png.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace {

Json formJson(const mm8::ClassFormIdentity &identity) {
    Json result = {{"nativeShadow", identity.nativeShadow}};
    if (identity.form) {
        result["id"] = identity.form->id;
        result["version"] = identity.form->version;
    }
    return result;
}

Json promotionJson(bool cleric = false, bool troll = false, bool minotaur = false, bool vampire = false, bool dragon = false, bool darkElf = false, bool lich = false, bool knightRelocations = false) {
    Json result = {{"version", 1}, {"game", "mm8"},
                   {"contract", (cleric || troll || minotaur || vampire || dragon || darkElf || lich || knightRelocations) ? "native-house-promotions-v1" : "native-knight-champion-house-v1"},
                   {"bindings", Json::array()}};
    const auto definitions = knightRelocations ? relocatedKnightBindings() : lich ? lichBindings() : darkElf ? darkElfBindings() : dragon ? dragonBindings() : vampire ? vampireBindings() :
        minotaur ? minotaurBindings() : troll ? trollBindings() : cleric ? clericBindings() : bindings();
    for (const auto &definition : definitions) {
        const auto &s = definition.scope;
        Json row = {{"scope", {{"source", "global"}, {"eventId", s.eventId}, {"nativeNpcId", s.nativeNpcId},
            {"surface", s.surface == MM8NpcTopicSurface::STREET ? "street" : "house"}, {"surfaceHouseId", s.surfaceHouseId}, {"npcHouseId", s.npcHouseId},
            {"loadedMapId", s.loadedMapId}, {"topicSlot", s.topicSlot}, {"mapFilename", s.mapFilename}}},
            {"participants", Json::array()}};
        for (const auto &participant : definition.participants) {
            Json policy = {{"source", formJson(participant.source)},
                {"role", participant.target ? "promote" : "honorary"}};
            if (participant.target)
                policy["target"] = formJson(*participant.target);
            row["participants"].push_back(std::move(policy));
        }
        result["bindings"].push_back(std::move(row));
    }
    return result;
}

Json classesJson() {
    Json result = {{"version", 1}, {"game", "mm8"}, {"forms", Json::array()}};
    for (const auto &identity : {source, target, honorary}) {
        auto form = formJson(identity);
        form["name"] = "Independent pack form";
        form["nativeTemplate"] = identity.nativeShadow;
        form["rules"] = {{"hpBase", 123}, {"hpPerLevel", 7},
            {"skills", Json::array({{{"skill", 12}, {"masteryCap", 4}, {"effectiveRankCap", 63}}})}};
        if (identity == source) {
            auto edge = formJson(target);
            edge["vitals"] = "preserve-current";
            form["promotions"] = Json::array({edge});
        }
        result["forms"].push_back(std::move(form));
    }
    return result;
}

Json recruitsJson() {
    return {{"version", 1}, {"game", "mm8"}, {"definitions", Json::array({{
        {"id", "example:body"}, {"version", 1}, {"name", "Native appearance pack recruit"}, {"nativeClass", 4},
        {"classForm", {{"id", source.form->id}, {"version", source.form->version}}}, {"portrait", 0}, {"voice", 0},
        {"level", 3}, {"equipment", "none"}, {"stats", {13, 13, 13, 13, 13, 13, 13}},
        {"skills", Json::array({{{"skill", 12}, {"level", 3}, {"mastery", 1}}})}}})},
        {"instances", Json::array({{{"id", "example:instance"}, {"definition", "example:body"}, {"version", 1}}})}};
}

mm8::ClassFormNativeContext packNativeClasses() {
    auto result = nativeContext();
    result.effectiveRankCaps.fill(63);
    result.classes.hpBase.fill(20);
    result.classes.hpPerLevel.fill(3);
    result.combat.ageThresholds = {50, 100, 150, 65535};
    for (auto &row : result.combat.ageStatPercent)
        row.fill(100);
    for (auto &row : result.combat.conditionStatPercent)
        row.fill(100);
    return result; // Native mastery ceilings remain zero; only the loaded registered form permits the recruit skill.
}

struct PackFixture {
    std::unique_ptr<SessionResourceFixture> resources;
    bool cleric;
    bool troll;
    bool minotaur;
    bool vampire;
    bool dragon;
    bool darkElf;
    bool lich;
    bool knightRelocations;
    MemoryFileSystem files{"synthetic selected-profile pack"};
    mm8::ClassFormNativeContext native = packNativeClasses();
    QuestScripts scripts;
    EvtProgram program = scripts.program();
    std::array<NPCTopic, 1000> topics;

    explicit PackFixture(bool withCleric = false, bool withTroll = false, bool withMinotaur = false, bool withVampire = false,
        bool withDragon = false, bool withDarkElf = false, bool withLich = false, bool withKnightRelocations = false) :
        resources(std::make_unique<SessionResourceFixture>(true, withCleric, withTroll, withMinotaur, withVampire || withLich, withDragon || withKnightRelocations, withDarkElf)),
        cleric(withCleric), troll(withTroll), minotaur(withMinotaur), vampire(withVampire), dragon(withDragon), darkElf(withDarkElf), lich(withLich), knightRelocations(withKnightRelocations) {
        resources->npcs.pOriginalNPCData[19].name = "Authored promoter";
        resources->npcs.pOriginalNPCData[19].house = static_cast<HouseId>(179);
        resources->npcs.pOriginalNPCData[19].dialogue_3_evt_id = 58;
        resources->npcs.pOriginalNPCData[65].name = "Authored continuation recipient";
        resources->npcs.pOriginalNPCData[65].dialogue_3_evt_id = 58;
        resources->npcs.pOriginalNPCData[64].name = "Authored independent follow-up resident";
        resources->npcs.pOriginalNPCData[64].dialogue_1_evt_id = 735;
        if (cleric) {
            resources->npcs.pOriginalNPCData[72].name = "Authored Cleric promoter";
            resources->npcs.pOriginalNPCData[72].house = static_cast<HouseId>(390);
            resources->npcs.pOriginalNPCData[72].dialogue_3_evt_id = 78;
            ClericQuestScripts().appendTo(program);
            for (int id : {78, 81, 737})
                topics[id].pTopic = "Synthetic Cleric topic label";
            for (int id : {301, 302, 303, 304, 305})
                topics[id - 1].pText = "Synthetic Cleric response";
        }
        if (troll) {
            resources->npcs.pOriginalNPCData[56].name = "Authored initial Troll promoter";
            resources->npcs.pOriginalNPCData[56].house = static_cast<HouseId>(339);
            resources->npcs.pOriginalNPCData[56].dialogue_2_evt_id = 36;
            resources->npcs.pOriginalNPCData[80].name = "Authored follow-up Troll promoter";
            resources->npcs.pOriginalNPCData[80].house = static_cast<HouseId>(339);
            resources->npcs.pOriginalNPCData[80].dialogue_1_evt_id = 734;
            TrollQuestScripts().appendTo(program);
            for (int event : {36, 734, 612})
                topics[event].pTopic = "Synthetic Troll topic label";
            for (int text : {401, 402, 403})
                topics[text - 1].pText = "Synthetic Troll response";
        }
        if (minotaur) {
            resources->npcs.pOriginalNPCData[71].name = "Authored Minotaur promoter";
            resources->npcs.pOriginalNPCData[71].house = static_cast<HouseId>(418);
            resources->npcs.pOriginalNPCData[71].dialogue_1_evt_id = 69;
            MinotaurQuestScripts().appendTo(program);
            for (int event : {69, 71, 740})
                topics[event].pTopic = "Synthetic Minotaur topic label";
            for (int text : {501, 502, 503, 504, 505, 506})
                topics[text - 1].pText = "Synthetic Minotaur response";
        }
        if (vampire) {
            resources->npcs.pOriginalNPCData[75].name = "Authored Vampire promoter";
            resources->npcs.pOriginalNPCData[75].house = static_cast<HouseId>(360);
            resources->npcs.pOriginalNPCData[75].dialogue_2_evt_id = 83;
            resources->npcs.pOriginalNPCData[75].dialogue_3_evt_id = 738;
            VampireQuestScripts().appendTo(program);
            for (int event : {83, 90, 739})
                topics[event].pTopic = "Synthetic Vampire topic label";
            topics[738].pTopic = "Synthetic independent adjacent topic";
            for (int text : {601, 602, 603, 604, 605, 606, 607})
                topics[text - 1].pText = "Synthetic Vampire response";
        }
        if (dragon) {
            resources->npcs.pOriginalNPCData[21].name = "Authored main Dragon promoter";
            resources->npcs.pOriginalNPCData[21].house = static_cast<HouseId>(178);
            resources->npcs.pOriginalNPCData[21].dialogue_3_evt_id = 62;
            resources->npcs.pOriginalNPCData[66].name = "Authored initially unplaced Dragon promoter";
            resources->npcs.pOriginalNPCData[66].house = HOUSE_INVALID;
            resources->npcs.pOriginalNPCData[66].dialogue_3_evt_id = 62;
            DragonQuestScripts().appendTo(program);
            for (int event : {62, 736})
                topics[event].pTopic = "Synthetic Dragon topic label";
            for (int text : {701, 702, 703, 704, 705})
                topics[text - 1].pText = "Synthetic Dragon response";
        }
        if (darkElf) {
            resources->npcs.pOriginalNPCData[55].name = "Authored rescued Dark Elf";
            resources->npcs.pOriginalNPCData[55].house = HOUSE_INVALID;
            resources->npcs.pOriginalNPCData[55].dialogue_2_evt_id = 25;
            resources->npcs.pOriginalNPCData[52].name = "Authored Dark Elf follow-up resident";
            resources->npcs.pOriginalNPCData[52].house = static_cast<HouseId>(304);
            resources->npcs.pOriginalNPCData[52].dialogue_3_evt_id = 733;
            DarkElfQuestScripts().appendTo(program);
            for (int event : {25, 38, 733})
                topics[event].pTopic = "Synthetic Dark Elf topic label";
            for (int text : {801, 802, 803})
                topics[text - 1].pText = "Synthetic Dark Elf response";
        }
        resources->npcs.pNPCData = resources->npcs.pOriginalNPCData;
        if (lich) {
            resources->npcs.pOriginalNPCData[74].name = "Authored initial Lich promoter";
            resources->npcs.pOriginalNPCData[74].house = static_cast<HouseId>(355);
            resources->npcs.pOriginalNPCData[74].dialogue_1_evt_id = 86;
            resources->npcs.pOriginalNPCData[75].name = "Authored later Lich promoter";
            resources->npcs.pOriginalNPCData[75].house = static_cast<HouseId>(360);
            resources->npcs.pOriginalNPCData[75].dialogue_3_evt_id = 738;
            LichQuestScripts().appendTo(program);
            for (int event : {86, 89, 738, 742})
                topics[event].pTopic = "Synthetic Lich topic label";
            for (int text : {901, 902, 903, 904, 905, 906})
                topics[text - 1].pText = "Synthetic Lich response";
        }
        topics[58].pTopic = "Synthetic initial label";
        topics[735].pTopic = "Synthetic follow-up label";
        for (int id : {101, 102, 103, 201, 202})
            topics[id - 1].pText = "Independent synthetic response";
        files.write(mm8::classFormManifestPath, Blob::fromString(classesJson().dump()));
        files.write(mm8::promotionManifestPath, Blob::fromString(promotionJson(cleric, troll, minotaur, vampire, dragon, darkElf, lich, knightRelocations).dump()));
        files.write(mm8::customRecruitManifestPath, Blob::fromString(recruitsJson().dump()));
    }

    MM8SessionResourceInputs inputs() const {
        MM8NpcDomains domains;
        domains.topics = cleric ? std::vector<uint32_t>{735, 81, 737} : std::vector<uint32_t>{735};
        if (troll)
            domains.topics.insert(domains.topics.end(), {36, 734, 612});
        if (minotaur)
            domains.topics.insert(domains.topics.end(), {71, 740});
        if (vampire)
            domains.topics.insert(domains.topics.end(), {90, 739});
        if (dragon)
            domains.topics.push_back(736);
        if (darkElf)
            domains.topics.push_back(38);
        if (lich)
            domains.topics.insert(domains.topics.end(), {89, 742});
        return resources->inputs(std::move(domains));
    }

    std::unique_ptr<MM8SessionResourceBundle> load() const {
        return mm8::loadMM8SessionPack(GameTitle::MM8, inputs(), files, native, program, topics);
    }
};

void writeAppearancePack(MemoryFileSystem &files) {
    const Json layer = {{"art", {{"image", "test.art:body"}}}, {"position", {4, 5}}};
    const Json model = {{"id", "test.art:rig"}, {"version", 3}, {"nativeTemplate", 20}, {"canvas", {173, 378}},
        {"poses", Json::array({{{"key", "body"}, {"layers", {layer}}}})}, {"equipment", Json::array()}};
    const Json appearance = {{"id", "test.art:hero"}, {"version", 2}, {"nativeShadow", 4}, {"name", "Independent profile artwork"},
        {"model", {{"id", "test.art:rig"}, {"version", 3}}},
        {"portraits", std::vector<Json>(56, {{"image", "test.art:portrait"}})},
        {"innBust", {{"image", "test.art:bust"}}}, {"creationBackground", {{"image", "test.art:background"}}}};
    Json source = {{"version", 1}, {"game", "mm8"}, {"assets", Json::array()},
        {"models", Json::array({model})}, {"appearances", Json::array({appearance})}};
    const std::array<std::pair<std::string, Sizei>, 4> assets = {{{"portrait", {59, 79}}, {"bust", {63, 73}},
        {"background", {172, 378}}, {"body", {4, 6}}}};
    for (const auto &[name, size] : assets) {
        source["assets"].push_back({{"id", "test.art:" + name}, {"path", name + ".png"}});
        files.write("mods/mm8/appearances/" + name + ".png", png::encode(RgbaImage::solid(Color(20, 40, 60), size)));
    }
    files.write(mm8::appearanceManifestPath, Blob::fromString(source.dump()));
}

mm8::AppearanceModelRequirements appearanceRequirements(const mm8::AppearanceModelRef &model, int nativeTemplate) {
    if (nativeTemplate != 20 || model != mm8::AppearanceModelRef{"test.art:rig", 3})
        throw Exception("Test appearance must use the selected template independently of its native shadow");
    return {model, {"body"}, {}};
}
} // namespace

UNIT_TEST(MM8PromotionManifest, CopiesExactIndependentRoutePoliciesAndNativeOrRegisteredTargets) {
    auto manifest = promotionJson();
    manifest["bindings"][1]["participants"][1]["target"] = {{"nativeShadow", 5}};
    auto bytes = Blob::fromString(manifest.dump());
    const auto parsed = mm8::parsePromotionQuestBindings(bytes, GameTitle::MM8);
    bytes = Blob::fromString("discarded caller input");
    manifest.clear();
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope, scope(58));
    EXPECT_EQ(parsed[1].scope, scope(735));
    EXPECT_EQ(parsed[0].participants[0].source, source);
    EXPECT_EQ(parsed[0].participants[0].target, target);
    EXPECT_EQ(parsed[1].participants[0].role, mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY);
    EXPECT_EQ(parsed[1].participants[1].target, (mm8::ClassFormIdentity{5, std::nullopt}));
}

UNIT_TEST(MM8PromotionManifest, RejectsImplicitOrUnknownPolicyAndDuplicateKeysAtEveryDepth) {
    const auto parse = [](const Json &value) { return mm8::parsePromotionQuestBindings(Blob::fromString(value.dump()), GameTitle::MM8); };
    auto value = promotionJson();
    value["bindings"][0]["participants"][0]["role"] = "native-shadow-alias";
    EXPECT_THROW(parse(value), Exception);
    value = promotionJson();
    value["bindings"][0]["participants"][0].erase("target");
    EXPECT_THROW(parse(value), Exception);
    value = promotionJson();
    value["bindings"][0]["participants"][1]["target"] = formJson(target);
    EXPECT_THROW(parse(value), Exception);
    value = promotionJson();
    value["bindings"][0]["participants"][0]["source"] = {{"nativeShadow", 4}};
    EXPECT_THROW(parse(value), Exception);
    value = promotionJson();
    value["bindings"][0]["scope"]["reward"] = 50000;
    EXPECT_THROW(parse(value), Exception);
    std::string duplicate = promotionJson().dump();
    const auto position = duplicate.find("\"nativeShadow\":4");
    ASSERT_NE(position, std::string::npos);
    duplicate.replace(position, 16, "\"nativeShadow\":4,\"nativeShadow\":4");
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(duplicate), GameTitle::MM8), Exception);
    value = promotionJson();
    value["contract"] = "future-unproved-family";
    EXPECT_THROW(parse(value), Exception);
}

UNIT_TEST(MM8PromotionManifest, BoundsNumbersDepthBytesTitleAndPresentFileWithoutSilentFallback) {
    auto value = promotionJson();
    value["bindings"][0]["participants"][0]["source"]["version"] = uint64_t{1} << 63;
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(value.dump()), GameTitle::MM8), Exception);
    value = promotionJson();
    value["bindings"][0]["scope"]["topicSlot"] = 2.0;
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(value.dump()), GameTitle::MM8), Exception);
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(promotionJson().dump()), GameTitle::MM7), Exception);
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(std::string(1024 * 1024 + 1, ' ')), GameTitle::MM8), Exception);
    const std::string deep = std::string(40, '[') + "0" + std::string(40, ']');
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(deep), GameTitle::MM8), Exception);
    MemoryFileSystem files("synthetic missing or malformed promotion file");
    EXPECT_TRUE(mm8::loadPromotionQuestBindings(files, GameTitle::MM8).empty());
    files.write(mm8::promotionManifestPath, Blob::fromString("broken"));
    EXPECT_THROW(mm8::loadPromotionQuestBindings(files, GameTitle::MM8), Exception);
    files.clear();
    files.write("mods/mm8/promotions.json/child", Blob::fromString("not an ordinary file"));
    EXPECT_THROW(mm8::loadPromotionQuestBindings(files, GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, MissingFilesRemainNativeOnlyAndMissingBindingsRemainExplicitlyInactive) {
    auto fixture = std::make_unique<PackFixture>();
    fixture->files.clear();
    const auto native = fixture->load();
    ASSERT_TRUE(native->view().classForms);
    EXPECT_TRUE(native->view().classForms->registeredForms().empty());
    EXPECT_EQ(native->view().classForms->nativeForms().size(), 16u);
    EXPECT_EQ(native->promotionQuestBindings(), nullptr);
    EXPECT_EQ(native->view().customRecruits, nullptr);
    fixture->files.write(mm8::classFormManifestPath, Blob::fromString(classesJson().dump()));
    fixture->files.write(mm8::customRecruitManifestPath, Blob::fromString(recruitsJson().dump()));
    fixture->topics.fill({}); // Inactive quest bindings need no selected reply/label table.
    const auto classesOnly = fixture->load();
    EXPECT_EQ(classesOnly->view().classForms->registeredForms().size(), 3u);
    ASSERT_TRUE(classesOnly->view().customRecruits);
    EXPECT_EQ(classesOnly->promotionQuestBindings(), nullptr);
}

UNIT_TEST(MM8SessionPack, OneLoadedClassSourceDrivesFactoriesAndCopiedLiveBindingsBeyondCallerLifetimes) {
    std::unique_ptr<MM8SessionResourceBundle> bundle;
    {
        auto fixture = std::make_unique<PackFixture>();
        bundle = fixture->load();
        EXPECT_EQ(fixture->files.read(mm8::classFormManifestPath).str(), classesJson().dump());
        fixture->files.clear();
        fixture->native.classes.hpBase.fill(1);
        fixture->program.clear();
        fixture->topics.fill({});
        fixture->resources->npcs.pOriginalNPCData[19].house = HOUSE_INVALID;
    }
    const auto &view = bundle->view();
    ASSERT_TRUE(view.classForms);
    EXPECT_EQ(view.classForms->resolve(4, source.form).rules.hpBase, 123);
    EXPECT_EQ(view.classForms->resolve(4).rules.hpBase, 20);
    ASSERT_TRUE(view.customRecruits);
    const auto definition = view.customRecruits->findDefinition("example:body");
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->classForm, source.form);
    ASSERT_EQ(view.forkContext->bindings().size(), 51u);
    const auto &bindings = view.forkContext->bindings();
    const auto selected = std::ranges::find(bindings, "example:instance", &MM8ForkCharacterBinding::instanceId);
    ASSERT_NE(selected, bindings.end());
    EXPECT_EQ(selected->rosterIndex, 50u);
    const auto body = mm8::makeCustomRecruit(*view.customRecruits, *selected,
        {view.portraits, view.inventory, view.presentation, view.beacons});
    EXPECT_EQ(body.character->mm8ClassForm, source.form);
    EXPECT_EQ(body.character->getSkillValue(SKILL_FIRE), CombinedSkillValue(3, MASTERY_NOVICE));
    ASSERT_TRUE(bundle->promotionQuestBindings());
    EXPECT_EQ(bundle->promotionQuestBindings()->resolve(scope(), QuestScripts().program(), source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, RejectsLateMalformedRecruitWithoutReplacingOrMutatingSelectedCandidate) {
    auto fixture = std::make_unique<PackFixture>();
    auto selected = fixture->load();
    const auto *identity = selected.get();
    const auto generation = selected->generation();
    const auto originalClasses = fixture->files.read(mm8::classFormManifestPath).str();
    auto recruit = recruitsJson();
    recruit["definitions"][0]["classForm"]["version"] = 99;
    fixture->files.write(mm8::customRecruitManifestPath, Blob::fromString(recruit.dump()));
    EXPECT_THROW(selected = fixture->load(), Exception);
    EXPECT_EQ(selected.get(), identity);
    EXPECT_EQ(selected->generation(), generation);
    EXPECT_EQ(selected->view().classForms->resolve(4, source.form).rules.hpBase, 123);
    EXPECT_EQ(fixture->files.read(mm8::classFormManifestPath).str(), originalClasses);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(scope(), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, RejectsChangedScopeGraphOrProgramAndMissingSelectedReplyBeforeReturningCandidate) {
    auto fixture = std::make_unique<PackFixture>();
    auto manifest = promotionJson();
    manifest["bindings"][1]["scope"]["nativeNpcId"] = 65;
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    EXPECT_THROW(fixture->load(), Exception);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(promotionJson().dump()));
    auto classes = classesJson();
    classes["forms"][0].erase("promotions");
    fixture->files.write(mm8::classFormManifestPath, Blob::fromString(classes.dump()));
    EXPECT_THROW(fixture->load(), Exception);
    fixture->files.write(mm8::classFormManifestPath, Blob::fromString(classesJson().dump()));
    fixture->scripts.initial[53].target_step = 61;
    fixture->program = fixture->scripts.program();
    EXPECT_THROW(fixture->load(), Exception);
    fixture->scripts = QuestScripts();
    fixture->scripts.followup[5].data.text_id = 1001;
    fixture->program = fixture->scripts.program();
    EXPECT_THROW(fixture->load(), Exception);
    fixture->scripts = QuestScripts();
    fixture->program = fixture->scripts.program();
    fixture->topics[201].pText.clear(); // Last follow-up reply, so an earlier successful response cannot hide the failure.
    EXPECT_THROW(fixture->load(), Exception);
}

UNIT_TEST(MM8SessionPack, UsesAuthoredNpcAndFrozenDomainsNeverLiveNpcEditsToAdmitBindings) {
    auto fixture = std::make_unique<PackFixture>();
    fixture->resources->npcs.pOriginalNPCData[19].house = HOUSE_INVALID;
    EXPECT_THROW(fixture->load(), Exception); // Mutable row19 still says179; it cannot repair the authored scope.
    fixture->resources->npcs.pOriginalNPCData[19].house = static_cast<HouseId>(179);
    const auto input = fixture->resources->inputs(); // Authored substitute64 now independently supplies the735 domain.
    fixture->resources->npcs.pNPCData[65].dialogue_3_evt_id = 735;
    EXPECT_TRUE(mm8::loadMM8SessionPack(GameTitle::MM8, input, fixture->files, fixture->native, fixture->program, fixture->topics));
    fixture->resources->npcs.pOriginalNPCData[64].dialogue_1_evt_id = 0; // Mutable64/65 cannot repair its missing authored receipt.
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, input, fixture->files, fixture->native, fixture->program, fixture->topics), Exception);
    fixture->resources->npcs.pOriginalNPCData[64].dialogue_1_evt_id = 735;
    fixture->resources->maps.pInfos[static_cast<MapId>(27)].fileName = "fixture.odm";
    EXPECT_THROW(fixture->load(), Exception); // Present elsewhere in the archive is not the bound native map row.
}

UNIT_TEST(MM8SessionPack, RefusesStrayExternalOwnersAndForeignTitleInsteadOfMixingDefinitionSources) {
    auto fixture = std::make_unique<PackFixture>();
    auto input = fixture->inputs();
    const auto external = forms();
    input.classForms = &external;
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, input, fixture->files, fixture->native, fixture->program, fixture->topics), Exception);
    auto withProgram = fixture->inputs();
    withProgram.promotionQuestProgram = &fixture->program;
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, withProgram, fixture->files, fixture->native, fixture->program, fixture->topics), Exception);
    auto withFork = fixture->inputs();
    const auto fork = makeMM8NativeForkContext();
    withFork.forkContext = &fork;
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, withFork, fixture->files, fixture->native, fixture->program, fixture->topics), Exception);
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM7, fixture->inputs(), fixture->files, fixture->native, fixture->program, fixture->topics), Exception);
}

UNIT_TEST(MM8PromotionManifest, SharedHouseContractAdmitsClericWhileLegacyKnightContractCannotWiden) {
    auto value = promotionJson(true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(value.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope, clericScope());
    EXPECT_EQ(parsed[1].scope, clericScope(737));
    value["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(value.dump()), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, ClericOnlyAndCombinedPacksUseIndependentCompleteSelectedFamilies) {
    auto fixture = std::make_unique<PackFixture>(true);
    auto selected = fixture->load();
    ASSERT_TRUE(selected->promotionQuestBindings());
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(clericScope(), fixture->program, source).promotion->target, target);
    EXPECT_THROW(selected->promotionQuestBindings()->resolve(scope(), fixture->program, source), Exception);
    auto both = promotionJson(true);
    const auto knight = promotionJson();
    for (const auto &row : knight["bindings"])
        both["bindings"].push_back(row);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(both.dump()));
    selected = fixture->load();
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(scope(), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(clericScope(737), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, ClericStartupRequiresAuthoredBootstrapAndEveryFrozenTopicAndReplyDefinition) {
    auto fixture = std::make_unique<PackFixture>(true);
    fixture->resources->npcs.pOriginalNPCData[72].dialogue_3_evt_id = 81;
    EXPECT_THROW(fixture->load(), Exception); // A live-equivalent reward topic cannot replace authored bootstrap78.
    fixture->resources->npcs.pOriginalNPCData[72].dialogue_3_evt_id = 78;
    for (int event : {78, 81, 737}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {301, 302, 303, 304, 305}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    const auto original = fixture->inputs();
    auto missingFutureDomain = original;
    missingFutureDomain.additionalNpcDomains.topics = {735};
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, missingFutureDomain, fixture->files,
        fixture->native, fixture->program, fixture->topics), Exception);
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8PromotionManifest, TrollRequiresGenericContractAndCopiesDifferentNpcAndColumnScopes) {
    auto manifest = promotionJson(false, true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope, trollScope());
    EXPECT_EQ(parsed[1].scope, trollScope(734));
    EXPECT_NE(parsed[0].scope.nativeNpcId, parsed[1].scope.nativeNpcId);
    EXPECT_NE(parsed[0].scope.topicSlot, parsed[1].scope.topicSlot);
    manifest["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, TrollAdmitsBothAuthoredSitesAndPostRecruitDefinitionWithoutGlobalRecruitProgram) {
    auto fixture = std::make_unique<PackFixture>(false, true);
    ASSERT_FALSE(fixture->program.hasEvent(35)); // No invented offer bootstrap prerequisite.
    ASSERT_FALSE(fixture->program.hasEvent(612)); // Native recruitment owns this topic, not the EVT program.
    const auto selected = fixture->load();
    ASSERT_TRUE(selected->promotionQuestBindings());
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(trollScope(), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(trollScope(734), fixture->program, source).promotion->target, target);
    EXPECT_THROW(selected->promotionQuestBindings()->resolve(scope(), fixture->program, source), Exception);
}

UNIT_TEST(MM8SessionPack, TrollStartupRejectsChangedSecondNpcColumnPostDefinitionOrReplyWithoutLiveWhitelist) {
    auto fixture = std::make_unique<PackFixture>(false, true);
    fixture->resources->npcs.pOriginalNPCData[80].dialogue_1_evt_id = 36;
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->npcs.pOriginalNPCData[80].dialogue_1_evt_id = 734;
    fixture->resources->npcs.pOriginalNPCData[56].dialogue_2_evt_id = 612;
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->npcs.pOriginalNPCData[56].dialogue_2_evt_id = 36;
    for (int event : {36, 734, 612}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {401, 402, 403}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    auto missingPostDomain = fixture->inputs();
    std::erase(missingPostDomain.additionalNpcDomains.topics, uint32_t{612});
    fixture->resources->npcs.pNPCData[56].dialogue_2_evt_id = 612;
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, missingPostDomain, fixture->files, fixture->native,
        fixture->program, fixture->topics), Exception); // Changed live values cannot admit an undefined post-topic.
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8SessionPack, AllThreeCompleteFamiliesCoexistWithIndependentScopesAndGraphs) {
    auto fixture = std::make_unique<PackFixture>(true, true);
    auto manifest = promotionJson(false, true);
    for (const auto &family : {promotionJson(), promotionJson(true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (const auto &route : {scope(), scope(735), clericScope(), clericScope(737), trollScope(), trollScope(734)})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(route, fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8PromotionManifest, MinotaurPairUsesSharedContractAndCannotWidenLegacyKnightAdmission) {
    auto manifest = promotionJson(false, false, true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope, minotaurScope());
    EXPECT_EQ(parsed[1].scope, minotaurScope(740));
    manifest["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, MinotaurStartupSealsOriginalBootstrapAndBothMissingItemReplies) {
    auto fixture = std::make_unique<PackFixture>(false, false, true);
    ASSERT_TRUE(fixture->load());
    fixture->resources->npcs.pOriginalNPCData[71].dialogue_1_evt_id = 71;
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->npcs.pOriginalNPCData[71].dialogue_1_evt_id = 69;
    for (int event : {69, 71, 740}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {501, 502, 503, 504, 505, 506}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    const auto selected = fixture->load();
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(minotaurScope(), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, MinotaurRequiresSelectedIndoorMapAndBootstrapProgram) {
    auto fixture = std::make_unique<PackFixture>(false, false, true);
    fixture->resources->maps.pInfos[static_cast<MapId>(35)].fileName = "d16.blv";
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->maps.pInfos[static_cast<MapId>(35)].fileName = "D24.blv";
    auto withoutBootstrap = EvtProgram();
    for (int event : {71, 740})
        for (const auto &instruction : fixture->program.function(event))
            withoutBootstrap.add(event, instruction);
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, fixture->inputs(), fixture->files, fixture->native,
        withoutBootstrap, fixture->topics), Exception);
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8SessionPack, AllFourCompleteFamiliesCoexistWithoutAnAssumedFamilyArraySize) {
    auto fixture = std::make_unique<PackFixture>(true, true, true);
    auto manifest = promotionJson(false, false, true);
    for (const auto &family : {promotionJson(), promotionJson(true), promotionJson(false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (const auto &route : {scope(), scope(735), clericScope(), clericScope(737), trollScope(), trollScope(734),
        minotaurScope(), minotaurScope(740)})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(route, fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8PromotionManifest, VampirePairUsesSharedContractWithoutWideningLegacyKnightAdmission) {
    auto manifest = promotionJson(false, false, false, true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope, vampireScope());
    EXPECT_EQ(parsed[1].scope, vampireScope(739));
    manifest["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, VampireStartupRequiresAllThreeMissingRepliesAndTheOriginalTopicColumn) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, true);
    EXPECT_FALSE(fixture->program.hasEvent(738)); // The adjacent Lich route is not an adapted Vampire dependency.
    ASSERT_TRUE(fixture->load());
    fixture->resources->npcs.pOriginalNPCData[75].dialogue_2_evt_id = 90;
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->npcs.pOriginalNPCData[75].dialogue_2_evt_id = 83;
    for (int event : {83, 90, 739}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {601, 602, 603, 604, 605, 606, 607}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    EXPECT_TRUE(fixture->load());
    EXPECT_EQ(fixture->resources->npcs.pOriginalNPCData[75].dialogue_3_evt_id, 738u);
}

UNIT_TEST(MM8SessionPack, VampireRequiresCanonicalOutdoorMapAndCompleteFourStepBootstrap) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, true);
    fixture->resources->maps.pInfos[static_cast<MapId>(6)].fileName = "out07.odm";
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->maps.pInfos[static_cast<MapId>(6)].fileName = "Out06.odm";
    EvtProgram truncated;
    for (int event : {83, 90, 739})
        for (const auto &instruction : fixture->program.function(event))
            if (event != 83 || instruction.step != 3)
                truncated.add(event, instruction);
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, fixture->inputs(), fixture->files, fixture->native,
        truncated, fixture->topics), Exception);
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8SessionPack, AllFiveCompleteFamiliesCoexistWithIndependentReplyPolicies) {
    auto fixture = std::make_unique<PackFixture>(true, true, true, true);
    auto manifest = promotionJson(false, false, false, true);
    for (const auto &family : {promotionJson(), promotionJson(true), promotionJson(false, true), promotionJson(false, false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (const auto &route : {scope(), scope(735), clericScope(), clericScope(737), trollScope(), trollScope(734),
        minotaurScope(), minotaurScope(740), vampireScope(), vampireScope(739)})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(route, fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8PromotionManifest, DragonAdmitsAllSixExactSitesWithoutWideningTheLegacyContract) {
    auto manifest = promotionJson(false, false, false, false, true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 6u);
    for (const auto &definition : parsed)
        EXPECT_NO_THROW((void)mm8::promotionQuestRouteSite(definition.scope));
    manifest["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionPack, DragonSealsOriginalUnplacedHouseSeparatelyFromItsThreeLiveSites) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, false, true);
    ASSERT_TRUE(fixture->load());
    for (int house : {175, 178}) {
        fixture->resources->npcs.pOriginalNPCData[66].house = static_cast<HouseId>(house);
        EXPECT_THROW(fixture->load(), Exception); // A currently valid destination cannot replace authored house zero.
    }
    fixture->resources->npcs.pOriginalNPCData[66].house = HOUSE_INVALID;
    for (int event : {62, 736}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {701, 702, 703, 704, 705}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    const auto selected = fixture->load();
    for (const auto &definition : dragonBindings())
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(definition.scope, fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, DragonRequiresEverySelectedMapAndEveryCompiledSitePolicy) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, false, true);
    for (const auto &[map, name] : std::array<std::pair<int, const char *>, 2>{{{20, "D09.blv"}, {28, "D17.blv"}}}) {
        fixture->resources->maps.pInfos[static_cast<MapId>(map)].fileName = "d16.blv";
        EXPECT_THROW(fixture->load(), Exception);
        fixture->resources->maps.pInfos[static_cast<MapId>(map)].fileName = name;
    }
    const auto complete = promotionJson(false, false, false, false, true);
    for (size_t omitted = 0; omitted < 6; ++omitted) {
        auto partial = complete;
        partial["bindings"].erase(partial["bindings"].begin() + omitted);
        fixture->files.write(mm8::promotionManifestPath, Blob::fromString(partial.dump()));
        EXPECT_THROW(fixture->load(), Exception);
    }
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(complete.dump()));
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8SessionPack, AllSixFamiliesCoexistWithSixteenExplicitRoutePolicies) {
    auto fixture = std::make_unique<PackFixture>(true, true, true, true, true);
    auto manifest = promotionJson(false, false, false, false, true);
    for (const auto &family : {promotionJson(), promotionJson(true), promotionJson(false, true),
        promotionJson(false, false, true), promotionJson(false, false, false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    ASSERT_EQ(manifest["bindings"].size(), 16u);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (const auto &route : {scope(), scope(735), clericScope(), clericScope(737), trollScope(), trollScope(734),
        minotaurScope(), minotaurScope(740), vampireScope(), vampireScope(739)})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(route, fixture->program, source).promotion->target, target);
    for (const auto &definition : dragonBindings())
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(definition.scope, fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8PromotionManifest, DarkElfAllowsOnlyItsExactStreetScopeAndKeepsLegacyKnightHouseOnly) {
    auto manifest = promotionJson(false, false, false, false, false, true);
    const auto parsed = mm8::parsePromotionQuestBindings(Blob::fromString(manifest.dump()), GameTitle::MM8);
    ASSERT_EQ(parsed.size(), 2u);
    EXPECT_EQ(parsed[0].scope.surface, MM8NpcTopicSurface::STREET);
    EXPECT_EQ(parsed[0].scope.surfaceHouseId, 0);
    for (int fault = 0; fault < 4; ++fault) {
        auto wrong = manifest;
        if (fault == 0) wrong["bindings"][0]["scope"]["surface"] = "house";
        if (fault == 1) wrong["bindings"][0]["scope"]["nativeNpcId"] = 52;
        if (fault == 2) wrong["bindings"][0]["scope"]["npcHouseId"] = 304;
        if (fault == 3) wrong["contract"] = "native-knight-champion-house-v1";
        EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(wrong.dump()), GameTitle::MM8), Exception);
    }
}

UNIT_TEST(MM8SessionPack, DarkElfBindsAuthoredStreetAndHouseDefinitionsAndItsDistinctFutureReply) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, false, false, true);
    ASSERT_TRUE(fixture->load());
    for (int event : {25, 38, 733}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    for (int text : {801, 802, 803}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    fixture->resources->npcs.pOriginalNPCData[55].house = static_cast<HouseId>(304);
    EXPECT_THROW(fixture->load(), Exception);
    fixture->resources->npcs.pOriginalNPCData[55].house = HOUSE_INVALID;
    EXPECT_TRUE(fixture->load());
}

UNIT_TEST(MM8SessionPack, AllSevenCompleteFamiliesCoexistWithEighteenIndependentSites) {
    auto fixture = std::make_unique<PackFixture>(true, true, true, true, true, true);
    auto manifest = promotionJson(false, false, false, false, false, true);
    for (const auto &family : {promotionJson(), promotionJson(true), promotionJson(false, true),
        promotionJson(false, false, true), promotionJson(false, false, false, true), promotionJson(false, false, false, false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    ASSERT_EQ(manifest["bindings"].size(), 18u);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (int event : {25, 733})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(darkElfScope(event), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(dragonScope(), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(scope(), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, LichRequiresOriginalBootstrapBothJarRepliesAndIndependentNpcColumns) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, false, false, false, true);
    ASSERT_TRUE(fixture->load());
    for (int text : {901, 902, 903, 904, 905, 906}) {
        const auto reply = std::exchange(fixture->topics[text - 1].pText, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[text - 1].pText = reply;
    }
    for (int event : {86, 89, 738, 742}) {
        const auto label = std::exchange(fixture->topics[event].pTopic, {});
        EXPECT_THROW(fixture->load(), Exception);
        fixture->topics[event].pTopic = label;
    }
    fixture->resources->npcs.pOriginalNPCData[75].dialogue_3_evt_id = 739;
    EXPECT_THROW(fixture->load(), Exception);
}

UNIT_TEST(MM8SessionPack, AllEightCompleteFamiliesCoexistWithTwentyIndependentSites) {
    auto fixture = std::make_unique<PackFixture>(true, true, true, true, true, true, true);
    auto manifest = promotionJson(false, false, false, false, false, false, true);
    for (const auto &family : {promotionJson(), promotionJson(true), promotionJson(false, true),
        promotionJson(false, false, true), promotionJson(false, false, false, true),
        promotionJson(false, false, false, false, true), promotionJson(false, false, false, false, false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    ASSERT_EQ(manifest["bindings"].size(), 20u);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (int event : {89, 738})
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(lichScope(event), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(vampireScope(), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(darkElfScope(), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8PromotionManifest, RelocatedKnightScopesRequireGeneralContractAndNeverExpandLegacyPair) {
    auto complete = promotionJson(false, false, false, false, false, false, false, true);
    ASSERT_EQ(mm8::parsePromotionQuestBindings(Blob::fromString(complete.dump()), GameTitle::MM8).size(), 7u);
    complete["contract"] = "native-knight-champion-house-v1";
    EXPECT_THROW((void)mm8::parsePromotionQuestBindings(Blob::fromString(complete.dump()), GameTitle::MM8), Exception);
    auto original = promotionJson();
    EXPECT_EQ(mm8::parsePromotionQuestBindings(Blob::fromString(original.dump()), GameTitle::MM8).size(), 2u);
    original["contract"] = "native-house-promotions-v1";
    EXPECT_EQ(mm8::parsePromotionQuestBindings(Blob::fromString(original.dump()), GameTitle::MM8).size(), 2u);
}

UNIT_TEST(MM8SessionPack, RelocatedKnightPreservesUnplacedAuthoredReceiptsAndDistinctSubstituteTopic) {
    auto fixture = std::make_unique<PackFixture>(false, false, false, false, false, false, false, true);
    const auto selected = fixture->load();
    for (const auto &definition : relocatedKnightBindings())
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(definition.scope, fixture->program, source).promotion->target, target);
    for (int npc : {64, 65}) {
        fixture->resources->npcs.pOriginalNPCData[npc].house = static_cast<HouseId>(179);
        EXPECT_THROW(fixture->load(), Exception);
        fixture->resources->npcs.pOriginalNPCData[npc].house = HOUSE_INVALID;
    }
    fixture->resources->npcs.pOriginalNPCData[64].dialogue_1_evt_id = 58;
    EXPECT_THROW(fixture->load(), Exception);
}

UNIT_TEST(MM8SessionPack, AllEightFamiliesWithCompleteKnightRelocationUseTwentyFiveExplicitSites) {
    auto fixture = std::make_unique<PackFixture>(true, true, true, true, true, true, true, true);
    auto manifest = promotionJson(false, false, false, false, false, false, false, true);
    for (const auto &family : {promotionJson(true), promotionJson(false, true), promotionJson(false, false, true),
        promotionJson(false, false, false, true), promotionJson(false, false, false, false, true),
        promotionJson(false, false, false, false, false, true), promotionJson(false, false, false, false, false, false, true)})
        for (const auto &row : family["bindings"])
            manifest["bindings"].push_back(row);
    ASSERT_EQ(manifest["bindings"].size(), 25u);
    fixture->files.write(mm8::promotionManifestPath, Blob::fromString(manifest.dump()));
    const auto selected = fixture->load();
    for (const auto &definition : relocatedKnightBindings())
        EXPECT_EQ(selected->promotionQuestBindings()->resolve(definition.scope, fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(dragonScope(736, 1), fixture->program, source).promotion->target, target);
    EXPECT_EQ(selected->promotionQuestBindings()->resolve(lichScope(738), fixture->program, source).promotion->target, target);
}

UNIT_TEST(MM8SessionPack, SelectedAppearanceFilesShareTheOwnedClassAndRecruitBundleAfterInputsDisappear) {
    std::unique_ptr<MM8SessionResourceBundle> retained;
    {
        auto fixture = std::make_unique<PackFixture>();
        writeAppearancePack(fixture->files);
        retained = mm8::loadMM8SessionPack(GameTitle::MM8, fixture->inputs(), fixture->files, fixture->native,
            fixture->program, fixture->topics, appearanceRequirements);
        fixture->files.clear();
    }
    const auto &view = retained->view();
    ASSERT_NE(view.appearances, nullptr);
    const auto *definition = view.appearances->resolve({4, mm8::AppearanceRef{"test.art:hero", 2}});
    ASSERT_NE(definition, nullptr);
    EXPECT_EQ(definition->model, (mm8::AppearanceModelRef{"test.art:rig", 3}));
    EXPECT_EQ(view.appearances->image(definition->portraits[55])[0][0], Color(20, 40, 60));
    EXPECT_EQ(view.appearances->image(definition->innBust).size(), Sizei(63, 73));
    EXPECT_EQ(view.appearances->requirements(definition->model).poses, std::vector<std::string>({"body"}));
    EXPECT_NE(view.classForms, nullptr);
    ASSERT_NE(view.customRecruits, nullptr);
    EXPECT_FALSE(view.customRecruits->instances().empty());
}

UNIT_TEST(MM8SessionPack, MissingAppearanceFilesStayNativeAndBadOrDuplicateProvidersCannotReplaceAnAcceptedBundle) {
    auto fixture = std::make_unique<PackFixture>();
    auto accepted = fixture->load();
    const auto generation = accepted->generation();
    ASSERT_NE(accepted->view().appearances, nullptr);
    EXPECT_TRUE(accepted->view().appearances->registeredAppearances().empty());
    fixture->files.write(mm8::appearanceManifestPath, Blob::fromString("broken"));
    EXPECT_THROW(fixture->load(), Exception);
    writeAppearancePack(fixture->files);
    EXPECT_THROW(fixture->load(), Exception); // Present models require the selected renderer's contract callback.
    auto input = fixture->inputs();
    input.appearances = accepted->view().appearances;
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, input, fixture->files, fixture->native,
        fixture->program, fixture->topics, appearanceRequirements), Exception);
    fixture->files.write("mods/mm8/appearances/bust.png", png::encode(RgbaImage::solid(Color(20, 40, 60), 1, 1)));
    EXPECT_THROW(mm8::loadMM8SessionPack(GameTitle::MM8, fixture->inputs(), fixture->files, fixture->native,
        fixture->program, fixture->topics, appearanceRequirements), Exception);
    EXPECT_EQ(accepted->generation(), generation);
    EXPECT_TRUE(accepted->view().appearances->registeredAppearances().empty());
}

UNIT_TEST(MM8PromotionManifest, RepairedCauriSitesRequireTheSelectedCanonicalProgramAndRemainUnavailableToLegacyParsing) {
    const auto program = repairedDarkElfProgram();
    auto manifest = promotionJson(false, false, false, false, false, true);
    manifest["bindings"][0]["scope"]["npcHouseId"] = 304;
    auto house = manifest["bindings"][0];
    house["scope"]["surface"] = "house";
    house["scope"]["surfaceHouseId"] = 304;
    house["scope"]["loadedMapId"] = 3;
    house["scope"]["mapFilename"] = "out03.odm";
    manifest["bindings"].push_back(house);
    const Blob bytes = Blob::fromString(manifest.dump());
    const auto parsed = mm8::parsePromotionQuestBindings(bytes, GameTitle::MM8, &program);
    ASSERT_EQ(parsed.size(), 3u);
    EXPECT_EQ(parsed[0].scope.npcHouseId, 304);
    EXPECT_EQ(parsed[2].scope.surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_THROW(mm8::parsePromotionQuestBindings(bytes, GameTitle::MM8), Exception);
    const auto original = DarkElfQuestScripts().program();
    EXPECT_THROW(mm8::parsePromotionQuestBindings(bytes, GameTitle::MM8, &original), Exception);
    for (int fault = 0; fault < 4; ++fault) {
        auto changed = manifest;
        if (fault == 0) changed["bindings"][2]["scope"]["nativeNpcId"] = 52;
        if (fault == 1) changed["bindings"][2]["scope"]["loadedMapId"] = 7;
        if (fault == 2) changed["bindings"][2]["scope"]["npcHouseId"] = 0;
        if (fault == 3) changed["bindings"][2]["scope"]["topicSlot"] = 2;
        EXPECT_THROW(mm8::parsePromotionQuestBindings(Blob::fromString(changed.dump()), GameTitle::MM8, &program), Exception);
    }
}

UNIT_TEST(MM8SessionPack, EnhancedMinotaurOnAProgramWithoutTheOriginalPromotionEventsStartsWithoutTheMod) {
    // A global.evt whose promotion events differ from MM8's made the enhanced Minotaur abort the game at startup.
    const char *saved = std::getenv("ENROTH_MM8_ENHANCED_MINOTAUR");
    const std::optional<std::string> original = saved ? std::optional<std::string>(saved) : std::nullopt;
    MM_AT_SCOPE_EXIT(original ? ::setenv("ENROTH_MM8_ENHANCED_MINOTAUR", original->c_str(), 1) : ::unsetenv("ENROTH_MM8_ENHANCED_MINOTAUR"));
    auto fixture = std::make_unique<PackFixture>();
    ::setenv("ENROTH_MM8_ENHANCED_MINOTAUR", "1", 1);
    const auto refused = fixture->load();
    ::unsetenv("ENROTH_MM8_ENHANCED_MINOTAUR");
    const auto plain = fixture->load();
    ASSERT_TRUE(refused);
    EXPECT_FALSE(refused->view().enhancedMinotaurDefaultPath);
    ASSERT_TRUE(refused->enhancedMinotaurRefusalReason());
    EXPECT_FALSE(refused->enhancedMinotaurRefusalReason()->empty());
    EXPECT_FALSE(plain->enhancedMinotaurRefusalReason());
    ASSERT_TRUE(refused->view().classForms);
    EXPECT_EQ(refused->view().classForms->registeredForms().size(), plain->view().classForms->registeredForms().size());
    EXPECT_EQ(refused->view().classForms->nativeForms().size(), plain->view().classForms->nativeForms().size());
    ASSERT_TRUE(refused->promotionQuestBindings());
    ASSERT_TRUE(plain->promotionQuestBindings());
}
