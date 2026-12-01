#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ArenaRules.h"
#include "Engine/MM8/MM8Executable.h"

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

static constexpr uint32_t imageStart = 0x430000;

static void word(std::string *bytes, uint32_t address, uint32_t value, int width = 4) {
    for (int i = 0; i < width; ++i)
        bytes->at(address - imageStart + i) = static_cast<char>(value >> (i * 8));
}

static std::string syntheticImage() {
    std::string bytes(0x504000 - imageStart, '\0');
    word(&bytes, 0x4BCAC3, 0x8000);
    word(&bytes, 0x4BCB05, 0x8000 + 257 * 96);
    word(&bytes, 0x4BCAFE, 96, 1);
    for (auto [index, target] : std::array<std::pair<int, uint32_t>, 4>{{
        {2, 0x43721A}, {3, 0x4370AB}, {4, 0x43702D}, {5, 0x436FF2}}})
        word(&bytes, 0x43724D + index * 4, target);
    for (auto [address, kind] : std::array<std::pair<uint32_t, int>, 3>{{{0x436FF2, 4}, {0x437004, 3}, {0x437016, 5}}}) {
        word(&bytes, address, 0x6A, 1);
        word(&bytes, address + 1, kind, 1);
    }
    for (uint32_t address : {0x436FF7u, 0x437009u, 0x43701Bu}) {
        word(&bytes, address, 0xE8, 1);
        word(&bytes, address + 1, 0x436FDC - address - 5);
    }
    // Independent synthetic ranges prove decoding uses the supplied operands, not a native inventory in source.
    word(&bytes, 0x43702D, 0x6A, 1);
    word(&bytes, 0x43702E, 2, 1);
    const std::array<uint32_t, 23> comparisons = {
        0x437034, 0x4370AB, 0x4370B7, 0x43721A, 0x437222, 0x43722A, 0x43722F, 0x437234, 0x43723C,
        0x43703D, 0x437042, 0x43704B, 0x437050, 0x437059, 0x43705E, 0x437067, 0x43706C,
        0x437075, 0x43707A, 0x437083, 0x437088, 0x437091, 0x43709D
    };
    for (uint32_t address : comparisons) {
        word(&bytes, address, 0xFE83, 2);
        word(&bytes, address + 2, 2, 1);
    }
    for (int i = 0; i < 20; ++i) {
        word(&bytes, 0x503138 + i * 8, i * 31);
        word(&bytes, 0x50313C + i * 8, -i * 17);
    }
    word(&bytes, 0x4BCBB2, 257);
    for (auto [address, value, width] : std::array<std::array<uint32_t, 3>, 15>{{
        {0x4BCB95, 50, 1}, {0x4BCB83, 100, 1}, {0x4BCB6E, 200, 4}, {0x4BCB5C, 500, 4},
        {0x4BCB98, 6, 1}, {0x4BCB86, 6, 1}, {0x4BCB74, 10, 1}, {0x4BCB59, 20, 1},
        {0x4BCB8F, 3, 1}, {0x4BCB7D, 7, 1}, {0x4BCB69, 11, 1}, {0x4BCAA4, 2, 1},
        {0x4BCA93, 100, 1}, {0x4BCB0F, 6, 1}, {0x4BC61D, 500, 4}}})
        word(&bytes, address, value, width);
    return bytes;
}

static mm8::Executable executable(const std::string &bytes) {
    return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, imageStart, Blob::fromString(bytes), bytes.size()));
}

static mm8::ArenaRules rules() {
    return mm8::decodeArenaRules(executable(syntheticImage()));
}

static std::vector<mm8::ArenaMonsterBinding> monsters(const mm8::ArenaRules &rules) {
    std::vector<mm8::ArenaMonsterBinding> result;
    for (size_t i = 1; i < rules.excludedMonsters.size(); ++i)
        result.push_back({static_cast<MonsterId>(i), static_cast<int>((i - 1) % 100) + 1, 0});
    return result;
}

class ArenaDraws : public RandomEngine {
 public:
    virtual int random(int high) override {
        bounds.push_back(high);
        return upper ? high - 1 : 0;
    }
    virtual float randomFloat() override { throw Exception("Unexpected Arena floating RNG draw"); }
    virtual int peek(int) const override { throw Exception("Unexpected Arena peek"); }
    virtual void seed(int) override {}
    bool upper = false;
    std::vector<int> bounds;
};

UNIT_TEST(MM8ArenaRules, CopiedRuntimeOperandsAndNativeBankBounds) {
    auto bytes = syntheticImage();
    word(&bytes, 0x4BCB95, 61, 1);
    const auto copied = mm8::decodeArenaRules(executable(bytes));
    EXPECT_EQ(copied.excludedMonsters.size(), 259);
    EXPECT_TRUE(copied.excludedMonsters[2]);
    EXPECT_FALSE(copied.excludedMonsters[1]);
    EXPECT_FALSE(copied.excludedMonsters[3]);
    EXPECT_EQ(copied.rewardMultipliers[0], 61);
    EXPECT_EQ(copied.placements[19], Vec3i(19 * 31, -19 * 17, 257));
    EXPECT_EQ(copied.actorLimit, 500);
    for (auto [address, value, width] : std::array<std::array<uint32_t, 3>, 6>{{
        {0x4BCAFE, 0, 1}, {0x43724D + 5 * 4, 0, 4}, {0x437034, 0, 1},
        {0x4BCB0F, 7, 1}, {0x4BCB59, 21, 1}, {0x4BC61D, 19, 4}}}) {
        auto bad = bytes;
        word(&bad, address, value, width);
        EXPECT_THROW((void) mm8::decodeArenaRules(executable(bad)), Exception);
    }
}

UNIT_TEST(MM8ArenaRules, AllTierRangesAndLordUsesFullLevelMinimum) {
    auto copied = rules();
    auto definitions = monsters(copied);
    copied.excludedMonsters.assign(copied.excludedMonsters.size(), false);
    for (ArenaLevel tier : {ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD}) {
        const auto prepared = mm8::prepareArenaFight(copied, tier, 20, definitions);
        const int minimum = tier == ARENA_LEVEL_LORD ? 20 : 10;
        const int maximum = tier == ARENA_LEVEL_PAGE ? 20 : tier == ARENA_LEVEL_SQUIRE ? 30 : 40;
        for (MonsterId id : prepared.candidates) {
            const int level = definitions[std::to_underlying(id) - 1].level;
            EXPECT_GE(level, minimum);
            EXPECT_LE(level, maximum);
        }
        EXPECT_EQ(prepared.reward, 20u * copied.rewardMultipliers[std::to_underlying(tier) - 1]);
    }
    auto high = mm8::prepareArenaFight(copied, ARENA_LEVEL_LORD, INT_MAX, definitions);
    EXPECT_EQ(high.reward, static_cast<uint32_t>(INT_MAX) * 500u);
    EXPECT_TRUE(std::ranges::all_of(high.candidates, [&](MonsterId id) { return definitions[std::to_underlying(id) - 1].level == 100; }));
    const auto zero = mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 0, definitions);
    EXPECT_EQ(zero.reward, 0u); // Native max starts0 even when all occupied effective levels are nonpositive.
}

UNIT_TEST(MM8ArenaRules, NativeDrawOrderReplacementAndCountEndpoints) {
    const auto copied = rules();
    const auto definitions = monsters(copied);
    for (ArenaLevel tier : {ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD}) {
        const auto prepared = mm8::prepareArenaFight(copied, tier, 20, definitions);
        for (bool upper : {false, true}) {
            ArenaDraws random;
            random.upper = upper;
            const auto plan = mm8::rollArenaFight(prepared, random);
            const int i = std::to_underlying(tier) - 1;
            EXPECT_EQ(plan.count, copied.countMinimum[i] + (upper ? std::max(0, copied.countRandomRange[i] - 1) : 0));
            ASSERT_EQ(random.bounds.size(), 6u + (tier == ARENA_LEVEL_LORD ? 0 : 1) + plan.count);
            for (int j = 0; j < 6; ++j)
                EXPECT_EQ(random.bounds[j], prepared.candidates.size());
            for (int j = 0; j < plan.count; ++j)
                EXPECT_EQ(plan.monsters[j], upper ? prepared.candidates.back() : prepared.candidates.front());
        }
    }
    auto prepared = mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 20, definitions);
    prepared.candidates.resize(1);
    ArenaDraws random;
    const auto plan = mm8::rollArenaFight(prepared, random);
    EXPECT_EQ(random.bounds.size(), 1u + 1 + plan.count);
    EXPECT_EQ(random.bounds.front(), 1);
}

UNIT_TEST(MM8ArenaRules, MissingDuplicateInactiveAndEmptyDefinitionsRefuseBeforeRandomness) {
    auto copied = rules();
    auto definitions = monsters(copied);
    definitions[9].aiType = 1;
    const auto prepared = mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 20, definitions);
    EXPECT_FALSE(std::ranges::contains(prepared.candidates, definitions[9].id));
    EXPECT_FALSE(std::ranges::contains(prepared.candidates, static_cast<MonsterId>(2)));
    auto bad = definitions;
    bad.pop_back();
    EXPECT_THROW((void) mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 20, bad), Exception);
    bad = definitions;
    bad.back().id = bad.front().id;
    EXPECT_THROW((void) mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 20, bad), Exception);
    for (auto &definition : definitions)
        definition.level = 0;
    EXPECT_THROW((void) mm8::prepareArenaFight(copied, ARENA_LEVEL_PAGE, 20, definitions), Exception);
    EXPECT_THROW((void) mm8::prepareArenaFight(copied, ARENA_LEVEL_INVALID, 20, definitions), Exception);
}

UNIT_TEST(MM8ArenaRules, NativeGoldAndVictoryWidthsWrapWithoutHirelingMath) {
    for (ArenaLevel tier : {ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD}) {
        const auto result = mm8::prepareArenaReward(tier, 500, 1000, 7);
        EXPECT_EQ(result.gold, 1500);
        EXPECT_EQ(result.wins, 8);
        EXPECT_EQ(result.nativeAward, 45 + std::to_underlying(tier));
    }
    EXPECT_EQ(mm8::prepareArenaReward(ARENA_LEVEL_PAGE, 1, INT_MAX, 255).gold, uint32_t{INT_MAX} + 1);
    EXPECT_EQ(mm8::prepareArenaReward(ARENA_LEVEL_PAGE, 1, INT_MAX, 255).wins, 0);
    EXPECT_EQ(mm8::prepareArenaReward(ARENA_LEVEL_LORD, 2, UINT32_MAX, 0).gold, 1);
    EXPECT_EQ(mm8::prepareArenaReward(ARENA_LEVEL_LORD, UINT32_MAX, UINT32_MAX, 0).gold, UINT32_MAX - 1);
    EXPECT_THROW((void) mm8::prepareArenaReward(ARENA_LEVEL_INVALID, 0, 0, 0), Exception);
}

UNIT_TEST(MM8ArenaRules, OwnedExecutableConfirmsTierContracts) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::Executable exe(data->read("mm8-rel.exe"));
    const auto copied = mm8::decodeArenaRules(exe);
    EXPECT_EQ(copied.excludedMonsters.size(), 259);
    EXPECT_EQ(copied.minimumLevel, 2);
    EXPECT_EQ(copied.maximumLevel, 100);
    EXPECT_EQ(copied.sampledKinds, 6);
    EXPECT_EQ(copied.rewardMultipliers, (std::array<int, 4>{50, 100, 200, 500}));
    EXPECT_EQ(copied.countMinimum, (std::array<int, 4>{6, 6, 10, 20}));
    EXPECT_EQ(copied.countRandomRange, (std::array<int, 4>{3, 7, 11, 0}));
    for (const Vec3i &position : copied.placements)
        EXPECT_EQ(position.z, 257);
}
