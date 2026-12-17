#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8NpcState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytes(std::span<const std::byte> value) {
    return std::string(reinterpret_cast<const char *>(value.data()), value.size());
}

static MM8NpcBacking patterned() {
    std::string npcs(MM8NpcBacking::npcByteSize, '\0');
    std::string groups(MM8NpcBacking::groupByteSize, '\0');
    for (size_t i = 0; i < npcs.size(); ++i)
        npcs[i] = static_cast<char>((i * 73 + (i >> 8) + 29) & 255);
    for (size_t i = 0; i < groups.size(); ++i)
        groups[i] = static_cast<char>((i * 37 + 91) & 255);
    return MM8NpcBacking(Blob::fromString(std::move(npcs)), Blob::fromString(std::move(groups)));
}

static MM8NpcDomains domains() {
    return {{0, 2}, {0, 2}, {0, 2}, {0, 2}, {0, 602, 649, 123456}, {0, 1, 32768, 65535}};
}

static std::vector<NPCData> authored() {
    std::vector<NPCData> result(MM8NpcBacking::npcCount);
    for (size_t i = 1; i < result.size(); ++i) {
        result[i].name = "NativeRow" + std::to_string(i);
        result[i].house = static_cast<HouseId>(0);
    }
    result[549].name.clear(); // Empty authored names are still explicit bindings.
    return result;
}

static MM8NpcContext context() {
    return MM8NpcContext(GameTitle::MM8, authored(), domains());
}

static MM8NpcBacking fixture() {
    MM8NpcBacking result = patterned();
    result.setDword(0, 0, 0); // Every other sentinel word stays arbitrary and unprojected.
    for (int i = 1; i < MM8NpcBacking::npcCount; ++i) {
        // Saved pointers are zero, one, high-bit stale addresses, independent of authored name presence.
        result.setDword(i, 0, i % 3 == 0 ? 0 : i % 3 == 1 ? 1 : 0xfedcba98);
        for (size_t offset : {4, 20, 24, 28, 32, 40, 44, 48, 52, 56, 60, 64})
            result.setDword(i, offset, 0);
    }
    for (int i = 0; i < MM8NpcBacking::groupCount; ++i)
        result.setGroup(i, i % 2 ? 32768 : 65535);
    return result;
}

static auto values(const NPCData &npc) {
    return std::tuple(npc.name, npc.portraitId, std::to_underlying(npc.flags), npc.fame, npc.rep,
                      npc.house, npc.profession, npc.greetingIndex, npc.canJoin, npc.field_24,
                      npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                      npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id,
                      npc.sex, npc.hasUsedAbility, npc.newsTopic);
}

static void expectSame(const MM8NpcState &actual, const MM8NpcState &expected) {
    ASSERT_EQ(actual.records.size(), expected.records.size());
    EXPECT_EQ(actual.groups, expected.groups);
    for (size_t i = 0; i < actual.records.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(values(actual.records[i]), values(expected.records[i]));
    }
}

TEST(MM8NpcState, ExactRawOwnersPreserveAllBitsAndCheckEveryBoundary) {
    const auto original = patterned();
    auto copy = MM8NpcBacking(Blob::view(original.npcBytes().data(), original.npcBytes().size()),
                             Blob::view(original.groupBytes().data(), original.groupBytes().size()));
    EXPECT_EQ(bytes(copy.npcBytes()), bytes(original.npcBytes()));
    EXPECT_EQ(bytes(copy.groupBytes()), bytes(original.groupBytes()));
    copy.setDword(550, 72, 0xffffffff);
    EXPECT_EQ(copy.dword(550, 72), 0xffffffff);
    copy.setGroup(50, 65535);
    EXPECT_EQ(copy.group(50), 65535);
    for (int id : {-1, 551, 5000}) {
        EXPECT_THROW(copy.dword(id, 0), Exception);
        EXPECT_THROW(copy.setDword(id, 0, 1), Exception);
    }
    for (size_t offset : {1, 75, 76})
        EXPECT_THROW(copy.setDword(0, offset, 1), Exception);
    for (int id : {-1, 51}) {
        EXPECT_THROW(copy.group(id), Exception);
        EXPECT_THROW(copy.setGroup(id, 1), Exception);
    }
    EXPECT_THROW((MM8NpcBacking(Blob::fromString(std::string(501 * 76, '\0')),
                               Blob::fromString(std::string(102, '\0')))), Exception);
    EXPECT_THROW((MM8NpcBacking(Blob::fromString(std::string(551 * 76, '\0')),
                               Blob::fromString(std::string(100, '\0')))), Exception);
}

TEST(MM8NpcState, CopiedCanonicalNamesIgnoreSavedPointersAndReplaceEveryScalarFromItsNativeOwner) {
    auto source = fixture();
    MM8NpcState state;
    state.records = authored();
    for (size_t i = 1; i < state.records.size(); ++i) {
        state.records[i].fame = 31;
        state.records[i].rep = -400;
        state.records[i].field_24 = -2;
        state.records[i].sex = SEX_FEMALE;
        state.records[i].hasUsedAbility = 5;
        state.records[i].newsTopic = 7;
    }
    {
        auto names = authored();
        auto ids = domains();
        MM8NpcContext copied(GameTitle::MM8, names, ids);
        names[550].name = "Changed after context construction";
        ids.topics.clear();
        applyMM8NpcState(source, copied, &state);
    }
    const auto expectedNames = authored();
    for (size_t i = 1; i < state.records.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(state.records[i].name, expectedNames[i].name);
        EXPECT_EQ(state.records[i].fame, std::bit_cast<int32_t>(source.dword(i, 12)));
        EXPECT_EQ(state.records[i].rep, std::bit_cast<int32_t>(source.dword(i, 16)));
        EXPECT_EQ(state.records[i].field_24, std::bit_cast<int32_t>(source.dword(i, 36)));
        EXPECT_EQ(state.records[i].sex, SEX_MALE);
        EXPECT_EQ(state.records[i].hasUsedAbility, std::bit_cast<int32_t>(source.dword(i, 68)));
        EXPECT_EQ(state.records[i].newsTopic, std::bit_cast<int32_t>(source.dword(i, 72)));
    }
    EXPECT_EQ(state.groups[0], 65535);
    EXPECT_EQ(state.groups[1], 32768);
    auto captured = patterned();
    captureMM8NpcState(state, &captured);
    EXPECT_EQ(bytes(captured.npcBytes()), bytes(source.npcBytes()));
    EXPECT_EQ(bytes(captured.groupBytes()), bytes(source.groupBytes()));
}

TEST(MM8NpcState, IsolatedMutableFieldsRetainPointersAndEveryOtherWireWord) {
    auto original = fixture();
    MM8NpcState state;
    applyMM8NpcState(original, context(), &state);
    NPCData &npc = state.records[550];
    npc.portraitId = 2;
    npc.flags = NpcFlags(0xfedcba98); // Includes hired and unnamed native bits, independent of any active roster.
    npc.rep = INT32_MIN;
    npc.sex = SEX_FEMALE;
    npc.hasUsedAbility = INT32_MAX;
    npc.house = static_cast<HouseId>(2);
    npc.profession = static_cast<NpcProfession>(2);
    npc.greetingIndex = 2;
    npc.canJoin = true;
    npc.dialogue_1_evt_id = 602;
    npc.dialogue_2_evt_id = 649;
    npc.dialogue_3_evt_id = 123456; // Explicit EVT binding, deliberately beyond any NPC text-count assumption.
    npc.dialogue_4_evt_id = 649;
    npc.dialogue_5_evt_id = 602;
    npc.dialogue_6_evt_id = 123456;
    state.groups[50] = 1;
    auto expected = original;
    for (size_t offset : {4, 20, 24, 28})
        expected.setDword(550, offset, 2);
    expected.setDword(550, 8, 0xfedcba98);
    expected.setDword(550, 16, 0x80000000);
    expected.setDword(550, 64, 1);
    expected.setDword(550, 68, INT32_MAX);
    expected.setDword(550, 32, 1);
    expected.setDword(550, 40, 602);
    expected.setDword(550, 44, 649);
    expected.setDword(550, 48, 123456);
    expected.setDword(550, 52, 649);
    expected.setDword(550, 56, 602);
    expected.setDword(550, 60, 123456);
    expected.setGroup(50, 1);
    captureMM8NpcState(state, &original); // Capturing back onto the caller's original owner is safe.
    EXPECT_EQ(bytes(original.npcBytes()), bytes(expected.npcBytes()));
    EXPECT_EQ(bytes(original.groupBytes()), bytes(expected.groupBytes()));
    MM8NpcState reloaded;
    applyMM8NpcState(original, context(), &reloaded);
    expectSame(reloaded, state);
}

TEST(MM8NpcState, ContextRequiresNativeShapeTitleSentinelAndExplicitUniqueDomains) {
    auto names = authored();
    EXPECT_THROW((MM8NpcContext(GameTitle::MM7, names, domains())), Exception);
    EXPECT_THROW((MM8NpcContext(GameTitle::MM8, std::span(names).first(501), domains())), Exception);
    names[0].name = "Unowned row0 name";
    EXPECT_THROW((MM8NpcContext(GameTitle::MM8, names, domains())), Exception);
    names = authored();
    names[0].hasUsedAbility = 1; // Only the runtime sentinel, not the authored context, owns this counter.
    EXPECT_THROW((MM8NpcContext(GameTitle::MM8, names, domains())), Exception);
    names = authored();
    names[550].sex = static_cast<Sex>(2);
    EXPECT_THROW((MM8NpcContext(GameTitle::MM8, names, domains())), Exception);
    names = authored();
    names[550].dialogue_6_evt_id = 777;
    EXPECT_THROW((MM8NpcContext(GameTitle::MM8, names, domains())), Exception);
    for (const auto &mutate : std::vector<std::function<void(MM8NpcDomains *)>>{
            [](auto *d) { d->topics.push_back(0); }, [](auto *d) { d->portraits.clear(); },
            [](auto *d) { d->houses.push_back(-1); }, [](auto *d) { d->topics.push_back(0x80000000); },
            [](auto *d) { d->news.push_back(0); }}) {
        auto ids = domains();
        mutate(&ids);
        EXPECT_THROW((MM8NpcContext(GameTitle::MM8, authored(), ids)), Exception);
    }
}

TEST(MM8NpcState, LateApplyRefusalsLeaveExistingRuntimeAndRetainedOwnerUnchanged) {
    const auto original = fixture();
    MM8NpcState state;
    applyMM8NpcState(original, context(), &state);
    const auto before = state;
    for (const auto &mutate : std::vector<std::function<void(MM8NpcBacking *)>>{
            [](auto *b) { b->setDword(0, 0, 1); }, [](auto *b) { b->setDword(550, 32, 2); },
            [](auto *b) { b->setDword(550, 32, 0xffffffff); }, [](auto *b) { b->setDword(550, 4, 0xffffffff); },
            [](auto *b) { b->setDword(550, 4, 1); }, // Explicit allowed IDs are sparse, not ordinal ranges.
            [](auto *b) { b->setDword(550, 20, 0xffffffff); }, [](auto *b) { b->setDword(550, 24, 3); },
            [](auto *b) { b->setDword(550, 28, 3); }, [](auto *b) { b->setDword(550, 60, 777); },
            [](auto *b) { b->setDword(550, 64, 2); }, [](auto *b) { b->setDword(550, 64, 256); },
            [](auto *b) { b->setDword(550, 64, 0xffffffff); },
            [](auto *b) { b->setGroup(50, 2); }}) {
        auto bad = original;
        mutate(&bad);
        EXPECT_THROW(applyMM8NpcState(bad, context(), &state), Exception);
        expectSame(state, before);
        auto captured = patterned();
        captureMM8NpcState(state, &captured);
        EXPECT_EQ(bytes(captured.npcBytes()), bytes(original.npcBytes()));
        EXPECT_EQ(bytes(captured.groupBytes()), bytes(original.groupBytes()));
    }
    MM8NpcState foreign;
    foreign.records.resize(501);
    EXPECT_THROW(applyMM8NpcState(original, context(), &foreign), Exception);
    EXPECT_EQ(foreign.records.size(), 501);
}

TEST(MM8NpcState, CanonicalNameAndLateDomainFailuresRefuseCaptureAtomically) {
    const auto original = fixture();
    MM8NpcState state;
    applyMM8NpcState(original, context(), &state);
    for (const auto &mutate : std::vector<std::function<void(NPCData *)>>{
            [](auto *n) { n->sex = static_cast<Sex>(2); }, [](auto *n) { n->sex = static_cast<Sex>(255); },
            [](auto *n) { n->name = "Renamed"; }, [](auto *n) { n->dialogue_6_evt_id = 777; },
            [](auto *n) { n->portraitId = 0xffffffff; }, [](auto *n) { n->house = static_cast<HouseId>(-1); },
            [](auto *n) { n->profession = static_cast<NpcProfession>(-1); }, [](auto *n) { n->greetingIndex = -1; }}) {
        auto changed = state;
        mutate(&changed.records[550]);
        auto output = patterned();
        const auto before = output;
        EXPECT_THROW(captureMM8NpcState(changed, &output), Exception);
        EXPECT_EQ(bytes(output.npcBytes()), bytes(before.npcBytes()));
        EXPECT_EQ(bytes(output.groupBytes()), bytes(before.groupBytes()));
    }
    for (int kind = 0; kind < 5; ++kind) {
        auto changed = state;
        if (kind == 0) changed.records[0].flags |= NPC_HIRED;
        if (kind == 1) changed.groups[50] = 2;
        if (kind == 2) changed.records.resize(501);
        if (kind == 3) changed.records[0].rep = -1;
        if (kind == 4) changed.records[0].sex = SEX_FEMALE;
        auto output = patterned();
        const auto before = output;
        EXPECT_THROW(captureMM8NpcState(changed, &output), Exception);
        EXPECT_EQ(bytes(output.npcBytes()), bytes(before.npcBytes()));
        EXPECT_EQ(bytes(output.groupBytes()), bytes(before.groupBytes()));
    }
    MM8NpcState fresh;
    auto output = original;
    EXPECT_THROW(captureMM8NpcState(fresh, &output), Exception);
}

TEST(MM8NpcState, MissingContextOrOutputRefusesWithoutPublishing) {
    auto original = fixture();
    auto bindings = context();
    auto retained = std::move(bindings);
    MM8NpcState state;
    // Intentionally exercise the checked moved-from context refusal.
    // NOLINTNEXTLINE(bugprone-use-after-move)
    EXPECT_THROW(applyMM8NpcState(original, bindings, &state), Exception);
    EXPECT_TRUE(state.records.empty());
    EXPECT_THROW(applyMM8NpcState(original, retained, nullptr), Exception);
    applyMM8NpcState(original, retained, &state);
    EXPECT_THROW(captureMM8NpcState(state, nullptr), Exception);
    auto moved = std::move(original);
    const auto before = state;
    // Intentionally exercise the checked moved-from backing refusal.
    // NOLINTNEXTLINE(bugprone-use-after-move)
    EXPECT_THROW(applyMM8NpcState(original, retained, &state), Exception);
    expectSame(state, before);
    EXPECT_EQ(moved.npcBytes().size(), MM8NpcBacking::npcByteSize);
}

TEST(MM8NpcState, SignedReputationAndAll551DailyCountersPersistWithoutNormalizingOtherWords) {
    auto original = fixture();
    const std::array<uint32_t, 3> signedBits = {0x80000000, 0x7fffffff, 0xffffffff};
    for (int i = 0; i < MM8NpcBacking::npcCount; ++i) {
        original.setDword(i, 68, signedBits[i % signedBits.size()]);
        if (i != 0) {
            original.setDword(i, 16, signedBits[(i + 1) % signedBits.size()]);
            original.setDword(i, 64, i % 2);
        }
    }
    MM8NpcState state;
    applyMM8NpcState(original, context(), &state);
    ASSERT_EQ(state.records[0].hasUsedAbility, INT32_MIN);
    for (int i = 0; i < MM8NpcBacking::npcCount; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(state.records[i].hasUsedAbility, std::bit_cast<int32_t>(original.dword(i, 68)));
        if (i != 0) {
            EXPECT_EQ(state.records[i].rep, std::bit_cast<int32_t>(original.dword(i, 16)));
            EXPECT_EQ(std::to_underlying(state.records[i].sex), i % 2);
        }
    }
    auto output = patterned();
    captureMM8NpcState(state, &output);
    EXPECT_EQ(bytes(output.npcBytes()), bytes(original.npcBytes()));
    // Native daily cleanup clears all551 full-width counters, including the otherwise opaque sentinel row.
    auto expected = original;
    for (int i = 0; i < MM8NpcBacking::npcCount; ++i) {
        state.records[i].hasUsedAbility = 0;
        expected.setDword(i, 68, 0);
    }
    captureMM8NpcState(state, &output);
    EXPECT_EQ(bytes(output.npcBytes()), bytes(expected.npcBytes()));
    EXPECT_EQ(bytes(output.groupBytes()), bytes(original.groupBytes()));
    MM8NpcState reloaded;
    applyMM8NpcState(output, context(), &reloaded);
    expectSame(reloaded, state);
}

TEST(MM8NpcState, NativePayloadWordsRoundTripEverySignedBoundaryWithoutAliasingGroupNewsOrPointers) {
    const auto original = fixture();
    for (int32_t value : {INT32_MIN, -1, 0, 1, INT32_MAX}) {
        SCOPED_TRACE(value);
        MM8NpcState state;
        applyMM8NpcState(original, context(), &state);
        for (size_t i = 1; i < state.records.size(); ++i) {
            state.records[i].fame = value;
            state.records[i].field_24 = value;
            state.records[i].newsTopic = value;
        }
        auto captured = original;
        captureMM8NpcState(state, &captured);
        auto expected = original;
        for (int i = 1; i < MM8NpcBacking::npcCount; ++i)
            for (size_t offset : {12, 36, 72})
                expected.setDword(i, offset, std::bit_cast<uint32_t>(value));
        EXPECT_EQ(bytes(captured.npcBytes()), bytes(expected.npcBytes()));
        EXPECT_EQ(bytes(captured.groupBytes()), bytes(original.groupBytes()));
        MM8NpcState restored;
        applyMM8NpcState(captured, context(), &restored);
        expectSame(restored, state);
    }
}
