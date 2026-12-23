#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8NpcResources.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::unique_ptr<NPCStats> provider() {
    auto result = std::make_unique<NPCStats>();
    result->pOriginalNPCData.assign(MM8NpcBacking::npcCount, NPCData());
    result->uNumNewNPCs = MM8NpcBacking::npcCount;
    for (size_t i = 1; i < result->pOriginalNPCData.size(); ++i) {
        NPCData &npc = result->pOriginalNPCData[i];
        npc.name = "Authored" + std::to_string(i);
        npc.portraitId = 2 + i % 3;
        npc.flags = NpcFlags(0x80000000u | static_cast<uint32_t>(i));
        npc.rep = static_cast<int>(i) - 300;
        npc.house = static_cast<HouseId>(2 + i % 2);
        npc.profession = static_cast<NpcProfession>(i % 3);
        npc.greetingIndex = 1 + i % 2;
        npc.canJoin = i % 2;
        npc.dialogue_1_evt_id = 600 + i % 50;
        npc.dialogue_2_evt_id = 649;
        npc.dialogue_6_evt_id = 1234;
        npc.sex = i % 2 ? SEX_FEMALE : SEX_MALE;
        npc.hasUsedAbility = -static_cast<int>(i);
    }
    result->pOriginalNPCData[549].name.clear(); // Empty canonical bindings are allowed too.
    result->pNPCData = result->pOriginalNPCData;
    for (size_t i = 0; i < result->pGroups.size(); ++i)
        result->pGroups[i] = result->pOriginalGroups[i] = static_cast<uint16_t>(i * 500 + 1);
    result->pGroups[50] = result->pOriginalGroups[50] = 65535;
    return result;
}

static std::string bytes(std::span<const std::byte> value) {
    return std::string(reinterpret_cast<const char *>(value.data()), value.size());
}

static auto fields(const NPCData &npc) {
    return std::tuple(npc.name, npc.portraitId, std::to_underlying(npc.flags), npc.fame, npc.rep,
                      npc.house, npc.profession, npc.greetingIndex, npc.canJoin, npc.field_24,
                      npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                      npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id,
                      npc.sex, npc.hasUsedAbility, npc.newsTopic);
}

static void expectProviderUnchanged(const NPCStats &actual, const NPCStats &before) {
    ASSERT_EQ(actual.pOriginalNPCData.size(), before.pOriginalNPCData.size());
    ASSERT_EQ(actual.pNPCData.size(), before.pNPCData.size());
    for (size_t i = 0; i < actual.pNPCData.size(); ++i) {
        EXPECT_EQ(fields(actual.pNPCData[i]), fields(before.pNPCData[i])) << i;
        EXPECT_EQ(fields(actual.pOriginalNPCData[i]), fields(before.pOriginalNPCData[i])) << i;
    }
    EXPECT_EQ(actual.pOriginalGroups, before.pOriginalGroups);
    EXPECT_EQ(actual.pGroups, before.pGroups);
}

UNIT_TEST(MM8NpcResources, FreshLiveCaptureOwnsAll551RowsAndUnsignedGroupsWithZeroPointers) {
    auto source = provider();
    source->pNPCData[0].hasUsedAbility = INT32_MIN;
    source->pNPCData[550].flags = NpcFlags(UINT32_MAX);
    source->pNPCData[550].rep = INT32_MIN;
    source->pNPCData[550].hasUsedAbility = INT32_MAX;
    const auto before = std::make_unique<NPCStats>(*source);
    const auto captured = captureMM8NewSessionNpcs(GameTitle::MM8, *source);
    EXPECT_EQ(captured.npcBytes().size(), 551 * 76);
    EXPECT_EQ(captured.groupBytes().size(), 51 * 2);
    for (int i = 0; i < MM8NpcBacking::npcCount; ++i) {
        EXPECT_EQ(captured.dword(i, 0), 0) << i;
        for (size_t offset : {12, 36, 72})
            EXPECT_EQ(captured.dword(i, offset), 0) << i;
    }
    EXPECT_EQ(captured.dword(0, 68), uint32_t{0x80000000});
    EXPECT_EQ(captured.dword(550, 8), UINT32_MAX);
    EXPECT_EQ(captured.dword(550, 16), uint32_t{0x80000000});
    EXPECT_EQ(captured.dword(550, 68), static_cast<uint32_t>(INT32_MAX));
    EXPECT_EQ(captured.group(50), 65535);
    MM8NpcState restored;
    applyMM8NpcState(captured, makeMM8NpcContext(GameTitle::MM8, *source), &restored);
    ASSERT_EQ(restored.records.size(), source->pNPCData.size());
    for (size_t i = 0; i < restored.records.size(); ++i)
        EXPECT_EQ(fields(restored.records[i]), fields(source->pNPCData[i])) << i;
    EXPECT_EQ(restored.groups, source->pGroups);
    expectProviderUnchanged(*source, *before);
}

UNIT_TEST(MM8NpcResources, LiveValuesNeverExpandAuthoredDomainsAndExplicitAdditionsAreCopied) {
    auto source = provider();
    source->pNPCData[550].portraitId = 777;
    source->pNPCData[550].house = static_cast<HouseId>(778);
    source->pNPCData[550].profession = static_cast<NpcProfession>(779);
    source->pNPCData[550].greetingIndex = 780;
    source->pNPCData[550].dialogue_6_evt_id = 123456;
    source->pGroups[50] = 33333;
    const auto before = std::make_unique<NPCStats>(*source);
    EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *source), Exception);
    MM8NpcDomains extra = {{777, 777}, {778}, {779}, {780}, {123456, 649}, {33333, 33333}};
    const auto context = makeMM8NpcContext(GameTitle::MM8, *source, extra);
    const auto captured = captureMM8NewSessionNpcs(GameTitle::MM8, *source, extra);
    extra = {};
    source->pOriginalNPCData[550].name = "Changed after context construction";
    source->pOriginalGroups.fill(0);
    MM8NpcState restored;
    applyMM8NpcState(captured, context, &restored);
    EXPECT_EQ(fields(restored.records[550]), fields(before->pNPCData[550]));
    EXPECT_EQ(restored.groups[50], 33333);
    EXPECT_EQ(captured.dword(550, 60), 123456);
    source->pOriginalNPCData = before->pOriginalNPCData;
    source->pOriginalGroups = before->pOriginalGroups;
    expectProviderUnchanged(*source, *before);
}

UNIT_TEST(MM8NpcResources, SelectedResidencesBindBeforeInitialOccupancyAndRemainFrozen) {
    auto source = provider();
    auto houses = std::make_unique<IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST>>();
    constexpr HouseId residence = static_cast<HouseId>(200), undefined = static_cast<HouseId>(201);
    (*houses)[residence].name = "Synthetic residence";
    (*houses)[residence].uType = HOUSE_TYPE_INVALID; // Named native residences need no service implementation.
    source->pNPCData[550].house = residence; // This destination has no initially assigned NPC.
    EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *source), Exception);
    auto domains = makeMM8NpcHouseDomains(GameTitle::MM8, *houses);
    ASSERT_EQ(domains.houses, std::vector<int>{std::to_underlying(residence)});
    const auto context = makeMM8NpcContext(GameTitle::MM8, *source, domains);
    auto captured = captureMM8NewSessionNpcs(context, *source);
    EXPECT_EQ(captured.dword(550, 20), std::to_underlying(residence));
    MM8NpcState restored;
    applyMM8NpcState(captured, context, &restored);
    EXPECT_EQ(restored.records[550].house, residence);
    const std::string before = bytes(captured.npcBytes());

    domains.houses.push_back(std::to_underlying(undefined));
    (*houses)[residence].name.clear();
    (*houses)[undefined].name = "Later provider edit";
    const NPCData allowed = restored.records[550];
    for (const auto &mutate : std::vector<std::function<void(NPCData *)>>{
            [house = undefined](auto *npc) { npc->house = house; },
            [](auto *npc) { npc->portraitId = 999999; },
            [](auto *npc) { npc->profession = static_cast<NpcProfession>(999999); },
            [](auto *npc) { npc->name = "Unbound name"; }}) {
        restored.records[550] = allowed;
        mutate(&restored.records[550]);
        EXPECT_THROW(captureMM8NpcState(restored, &captured), Exception);
        EXPECT_EQ(bytes(captured.npcBytes()), before);
    }
    restored.records[550] = allowed;
    captureMM8NpcState(restored, &captured);
    EXPECT_EQ(bytes(captured.npcBytes()), before);
    EXPECT_THROW(makeMM8NpcHouseDomains(GameTitle::MM6, *houses), Exception);
    EXPECT_THROW(makeMM8NpcHouseDomains(GameTitle::MM7, *houses), Exception);
}

UNIT_TEST(MM8NpcResources, SelectedStaticDefinitionsUseGreetingAndRawEventLabelIndexesOnly) {
    auto source = provider();
    std::array<NPCTopic, 1000> topics;
    auto houses = std::make_unique<IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST>>();
    (*houses)[static_cast<HouseId>(200)].name = "Authored residence";
    source->pNPCGreetings[100].pGreeting1 = "First greeting";
    source->pNPCGreetings[101].pGreeting2 = "Later greeting only";
    source->pNPCGreetings[102].authored = true;
    source->pNPCGreetings.back().pGreeting1 = "Last authored greeting";
    topics[170].pTopic = "Authored event label";
    topics[171].pText = "Question/message text alone does not define an event";
    topics.back().pTopic = "Last authored event label";
    const auto domains = makeMM8NpcDefinitionDomains(GameTitle::MM8, source->pNPCGreetings, topics, source->pCatchPhrases, *houses);
    EXPECT_EQ(domains.greetings, (std::vector<int>{100, 101, 205}));
    EXPECT_EQ(domains.topics, (std::vector<uint32_t>{170, 999})); // Neither text index171 nor label index minus one.
    EXPECT_EQ(domains.houses, std::vector<int>{200});
    EXPECT_TRUE(domains.portraits.empty());
    EXPECT_TRUE(domains.professions.empty());
    EXPECT_TRUE(domains.news.empty());
    source->pNPCData[550].greetingIndex = 101;
    source->pNPCData[550].dialogue_6_evt_id = 170;
    source->pNPCData[550].house = static_cast<HouseId>(200);
    EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *source), Exception);
    const auto captured = captureMM8NewSessionNpcs(GameTitle::MM8, *source, domains);
    EXPECT_EQ(captured.dword(550, 28), 101u);
    EXPECT_EQ(captured.dword(550, 60), 170u);
    EXPECT_EQ(captured.dword(550, 20), 200u);

    auto withSilence = makeMM8NpcDefinitionDomains(GameTitle::MM8, source->pNPCGreetings, topics, source->pCatchPhrases, *houses, true);
    EXPECT_EQ(withSilence.greetings, (std::vector<int>{100, 101, 102, 205}));
    const auto context = makeMM8NpcContext(GameTitle::MM8, *source, std::move(withSilence));
    source->pNPCData[550].greetingIndex = 102;
    EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *source, domains), Exception);
    EXPECT_EQ(captureMM8NewSessionNpcs(context, *source).dword(550, 28), 102u);
    source->pNPCData[550].greetingIndex = 103;
    EXPECT_THROW(captureMM8NewSessionNpcs(context, *source), Exception);
}

UNIT_TEST(MM8NpcResources, SelectedDefinitionSnapshotDoesNotExpandAfterStaticOrLiveEdits) {
    auto source = provider();
    std::array<NPCTopic, 1000> topics;
    auto houses = std::make_unique<IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST>>();
    source->pNPCGreetings[100].pGreeting1 = "Authored greeting";
    topics[170].pTopic = "Authored event label";
    topics[171].pText = "Text-only slot";
    auto domains = makeMM8NpcDefinitionDomains(GameTitle::MM8, source->pNPCGreetings, topics, source->pCatchPhrases, *houses);
    const auto context = makeMM8NpcContext(GameTitle::MM8, *source, domains);
    source->pNPCData[550].greetingIndex = 100;
    source->pNPCData[550].dialogue_6_evt_id = 170;
    auto captured = captureMM8NewSessionNpcs(context, *source);
    const auto original = bytes(captured.npcBytes());
    MM8NpcState state;
    applyMM8NpcState(captured, context, &state);
    // Neither a live NPC edit nor later edits to the same selected tables can rederive an existing context.
    source->pNPCGreetings[102].pGreeting1 = "Later definition";
    topics[172].pTopic = "Later event label";
    source->pNPCData[550].greetingIndex = 102;
    source->pNPCData[550].dialogue_6_evt_id = 172;
    domains.greetings.push_back(102);
    domains.topics.push_back(172);
    source->pNPCGreetings[100] = {};
    topics[170] = {};
    const NPCData allowed = state.records[550];
    for (const auto &mutate : std::vector<std::function<void(NPCData *)>>{
            [](auto *npc) { npc->greetingIndex = 102; },
            [](auto *npc) { npc->greetingIndex = 103; }, // Still-default greeting row.
            [](auto *npc) { npc->dialogue_6_evt_id = 172; },
            [](auto *npc) { npc->dialogue_6_evt_id = 171; }, // Text-only row.
            [](auto *npc) { npc->dialogue_6_evt_id = 169; }, // No one-based text/event alias.
            [](auto *npc) { npc->dialogue_6_evt_id = 173; }, // Still-default topic row.
            [](auto *npc) { npc->portraitId = 999999; },
            [](auto *npc) { npc->house = static_cast<HouseId>(999999); }}) {
        state.records[550] = allowed;
        mutate(&state.records[550]);
        EXPECT_THROW(captureMM8NpcState(state, &captured), Exception);
        EXPECT_EQ(bytes(captured.npcBytes()), original);
    }
    EXPECT_THROW(captureMM8NewSessionNpcs(context, *source), Exception);
    state.records[550] = allowed;
    captureMM8NpcState(state, &captured); // Removing source definitions does not invalidate their copied snapshot.
    EXPECT_EQ(bytes(captured.npcBytes()), original);
}

UNIT_TEST(MM8NpcResources, FutureGroupNewsUsesOnlyFrozenNonemptySelectedDefinitions) {
    auto source = provider();
    source->pOriginalGroups.fill(0);
    source->pGroups.fill(0);
    source->pCatchPhrases[0] = "NULL remains separate";
    source->pCatchPhrases[10] = "Synthetic future story news";
    source->pCatchPhrases.back() = "Synthetic last storage row";
    source->pNPCGreetings[100].pGreeting1 = "Authored greeting";
    std::array<NPCTopic, 1000> topics;
    topics[170].pTopic = "Authored event label";
    auto houses = std::make_unique<IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST>>();
    const auto domains = makeMM8NpcDefinitionDomains(GameTitle::MM8, source->pNPCGreetings, topics, source->pCatchPhrases, *houses);
    EXPECT_EQ(domains.news, (std::vector<uint16_t>{10, 299}));
    source->pGroups[50] = 10; // No group used this selected definition at startup.
    EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *source), Exception);
    const auto context = makeMM8NpcContext(GameTitle::MM8, *source, domains);
    auto captured = captureMM8NewSessionNpcs(context, *source);
    EXPECT_EQ(captured.group(50), 10);
    MM8NpcState restored;
    applyMM8NpcState(captured, context, &restored);
    EXPECT_EQ(restored.groups[50], 10);
    const auto before = bytes(captured.groupBytes());
    source->pCatchPhrases[10].clear();
    source->pCatchPhrases[11] = "Later table edits cannot expand the frozen owner";
    source->pGroups[50] = 11;
    EXPECT_THROW(captureMM8NewSessionNpcs(context, *source), Exception);
    restored.groups[50] = 11;
    EXPECT_THROW(captureMM8NpcState(restored, &captured), Exception);
    EXPECT_EQ(bytes(captured.groupBytes()), before);
    restored.groups[50] = 10;
    captureMM8NpcState(restored, &captured);
    EXPECT_EQ(bytes(captured.groupBytes()), before);
}

UNIT_TEST(MM8NpcResources, UndefinedOrForeignSelectedDefinitionTablesRefuse) {
    std::array<NPCGreeting, 206> greetings;
    std::array<std::string, 300> news;
    std::array<NPCTopic, 1000> topics;
    auto houses = std::make_unique<IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST>>();
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, news, *houses), Exception);
    greetings[0].pGreeting1 = "NULL does not define a greeting";
    topics[0].pTopic = "NULL does not define an event";
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, news, *houses), Exception);
    topics[170].pText = "Text is not a topic definition";
    greetings[100].pGreeting1 = "Greeting";
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, news, *houses), Exception);
    topics[170].pTopic = "Event label";
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_THROW(makeMM8NpcDefinitionDomains(title, greetings, topics, news, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, {}, topics, news, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, {}, news, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, std::span(greetings).first(205), topics, news, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, std::span(topics).first(999), news, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, {}, *houses), Exception);
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, std::span(news).first(299), *houses), Exception);
    greetings = {};
    EXPECT_THROW(makeMM8NpcDefinitionDomains(GameTitle::MM8, greetings, topics, news, *houses), Exception);
}

UNIT_TEST(MM8NpcResources, LateNameDomainAndSentinelChangesLeavePreviousOutputAndProviderUntouched) {
    for (const auto &mutate : std::vector<std::function<void(NPCStats *)>>{
            [](auto *p) { p->pNPCData[550].name = "Unbound"; },
            [](auto *p) { p->pNPCData[0].rep = 1; },
            [](auto *p) { p->pNPCData[0].sex = SEX_FEMALE; },
            [](auto *p) { p->pNPCData[550].sex = static_cast<Sex>(2); },
            [](auto *p) { p->pGroups[50] = 33333; }}) {
        auto source = provider();
        auto output = captureMM8NewSessionNpcs(GameTitle::MM8, *source);
        const auto originalNpcs = bytes(output.npcBytes());
        const auto originalGroups = bytes(output.groupBytes());
        mutate(source.get());
        const auto before = std::make_unique<NPCStats>(*source);
        EXPECT_THROW(output = captureMM8NewSessionNpcs(GameTitle::MM8, *source), Exception);
        EXPECT_EQ(bytes(output.npcBytes()), originalNpcs);
        EXPECT_EQ(bytes(output.groupBytes()), originalGroups);
        expectProviderUnchanged(*source, *before);
    }
}

UNIT_TEST(MM8NpcResources, NativePayloadWordsHaveAnOwnerIndependentOfAuthoredDefaultsAndFrozenIdDomains) {
    for (int NPCData::*field : {&NPCData::fame, &NPCData::field_24, &NPCData::newsTopic}) {
        auto source = provider();
        source->pOriginalNPCData[550].*field = 17;
        source->pNPCData[550].*field = INT32_MIN;
        const auto before = std::make_unique<NPCStats>(*source);
        const auto context = makeMM8NpcContext(GameTitle::MM8, *source);
        auto captured = captureMM8NewSessionNpcs(context, *source);
        MM8NpcState restored;
        applyMM8NpcState(captured, context, &restored);
        EXPECT_EQ(restored.records[550].*field, INT32_MIN);
        expectProviderUnchanged(*source, *before);
        source->pOriginalNPCData[550].*field = -1;
        source->pNPCData[550].*field = INT32_MAX;
        captured = captureMM8NewSessionNpcs(context, *source);
        applyMM8NpcState(captured, context, &restored);
        EXPECT_EQ(restored.records[550].*field, INT32_MAX);
    }
}

UNIT_TEST(MM8NpcResources, ShapeTitleAndExplicitNumericDomainRefusalsPrecedePublication) {
    auto source = provider();
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_THROW(makeMM8NpcContext(title, *source), Exception);
        EXPECT_THROW(captureMM8NewSessionNpcs(title, *source), Exception);
    }
    for (const auto &mutate : std::vector<std::function<void(NPCStats *)>>{
            [](auto *p) { p->pOriginalNPCData.resize(501); },
            [](auto *p) { p->pNPCData.resize(501); },
            [](auto *p) { p->uNumNewNPCs = 550; },
            [](auto *p) { p->pOriginalNPCData[0].name = "Nonneutral"; },
            [](auto *p) { p->pOriginalNPCData[550].portraitId = UINT32_MAX; },
            [](auto *p) { p->pOriginalNPCData[550].dialogue_6_evt_id = UINT32_MAX; },
            [](auto *p) { p->pOriginalNPCData[550].greetingIndex = -1; }}) {
        auto bad = provider();
        mutate(bad.get());
        EXPECT_THROW(captureMM8NewSessionNpcs(GameTitle::MM8, *bad), Exception);
    }
    MM8NpcDomains badExtra;
    badExtra.houses = {-1};
    EXPECT_THROW(makeMM8NpcContext(GameTitle::MM8, *source, badExtra), Exception);
    badExtra = {};
    badExtra.topics = {UINT32_MAX};
    EXPECT_THROW(makeMM8NpcContext(GameTitle::MM8, *source, badExtra), Exception);
    MM8NpcDomains upper;
    upper.topics = {static_cast<uint32_t>(INT32_MAX)};
    source->pNPCData[550].dialogue_6_evt_id = INT32_MAX;
    EXPECT_EQ(captureMM8NewSessionNpcs(GameTitle::MM8, *source, upper).dword(550, 60), static_cast<uint32_t>(INT32_MAX));
}
