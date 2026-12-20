#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8WeaponSlaying.h"

#include "Utility/Exception.h"

static constexpr uint32_t start = 0x430000;

static void word(std::string *bytes, uint32_t address, uint32_t value, int width = 4) {
    for (int i = 0; i < width; ++i)
        bytes->at(address - start + i) = static_cast<char>(value >> (8 * i));
}

static std::string synthetic() {
    std::string bytes(0x490000 - start, '\0');
    for (auto [index, target] : std::array<std::pair<int, uint32_t>, 4>{{
        {0, 0x437174}, {6, 0x43711D}, {1, 0x4370C2}, {7, 0x4371AD}}})
        word(&bytes, 0x43724D + 4 * index, target);
    const std::array<std::array<uint32_t, 3>, 4> enchants = {{{0x48E3D1, 0x48E4EA, 0x48E73F},
        {0x48E3E6, 0x48E4FF, 0x48E754}, {0x48E3F6, 0x48E50D, 0x48E761}, {0x48E403, 0x48E516, 0x48E76A}}};
    for (int branch = 0; branch < 4; ++branch) {
        for (auto address : enchants[branch]) {
            word(&bytes, address, 0xF883, 2);
            word(&bytes, address + 2, 11 + branch, 1);
        }
    }
    for (uint32_t address : {0x437174u, 0x437179u, 0x437182u, 0x43718Au, 0x437196u, 0x4371A2u,
        0x43711Du, 0x437122u, 0x43712Bu, 0x437130u, 0x437139u, 0x43713Eu, 0x437147u, 0x43714Cu,
        0x437155u, 0x43715Au, 0x437163u, 0x43716Cu, 0x4370C2u, 0x4370C7u, 0x4370D0u, 0x4370D8u,
        0x4370E4u, 0x4370ECu, 0x4370F8u, 0x4370FDu, 0x437106u, 0x437112u, 0x4371ADu, 0x4371B2u,
        0x4371BBu, 0x4371C0u, 0x4371C5u, 0x4371CAu, 0x4371CFu, 0x4371D4u, 0x4371D9u, 0x4371E1u,
        0x4371E9u, 0x4371F1u, 0x4371F9u, 0x4371FEu, 0x437203u, 0x437208u, 0x437210u, 0x437215u}) {
        word(&bytes, address, 0xFE83, 2);
        word(&bytes, address + 2, 2, 1);
    }
    word(&bytes, 0x48E3EE, 0xFA81, 2);
    word(&bytes, 0x48E3F0, 701);
    word(&bytes, 0x48E3FB, 0xFA81, 2);
    word(&bytes, 0x48E3FD, 702);
    word(&bytes, 0x48E504, 0x7D81, 2);
    word(&bytes, 0x48E507, 701);
    word(&bytes, 0x48E759, 0x3F81, 2);
    word(&bytes, 0x48E75B, 701);
    return bytes;
}

static mm8::WeaponSlayingRules decode(std::string bytes) {
    return mm8::decodeWeaponSlayingRules(mm8::Executable(makeSyntheticPe(
        0x38A317B0, 0xC1D000, start, Blob::fromString(std::move(bytes)), 0x490000 - start)));
}

UNIT_TEST(MM8WeaponSlaying, SuppliedOperandsAndInclusiveEndpoints) {
    auto bytes = synthetic();
    word(&bytes, 0x437174 + 2, 5, 1);
    word(&bytes, 0x437179 + 2, 7, 1);
    const auto rules = decode(bytes);
    for (int id = -1; id < 10; ++id)
        EXPECT_EQ(mm8::weaponSlays(rules, 1, 11, id, true), id == 2 || (id >= 5 && id <= 7));
    EXPECT_FALSE(mm8::weaponSlays(rules, 1, 99, 2, true));
    EXPECT_TRUE(mm8::weaponSlays(rules, 701, 0, 2, false));
    EXPECT_TRUE(mm8::weaponSlays(rules, 702, 0, 2, true));
    EXPECT_FALSE(mm8::weaponSlays(rules, 702, 0, 2, false));
    EXPECT_FALSE(mm8::weaponSlays(rules, 701, 11, 8, true));
    EXPECT_TRUE(mm8::weaponSlays(rules, 701, 11, 5, true));
    EXPECT_FALSE(mm8::weaponSlays(rules, 701, 0, 5, true));
    for (int item : {507, 508, 517, 527})
        EXPECT_FALSE(mm8::weaponSlays(rules, item, 0, 2, true));
}

UNIT_TEST(MM8WeaponSlaying, RefusesChangedDispatchMalformedBoundsAndConsumerDisagreement) {
    const auto bytes = synthetic();
    for (auto [address, value, width] : std::array<std::array<uint32_t, 3>, 7>{{
        {0x43724D, 0, 4}, {0x437174, 0, 1}, {0x437174 + 2, 0, 1},
        {0x437179 + 2, 1, 1}, {0x48E4FF + 2, 99, 1}, {0x48E75B, 703, 4}, {0x48E3FD, 0, 4}}}) {
        SCOPED_TRACE(address);
        auto bad = bytes;
        word(&bad, address, value, width);
        EXPECT_THROW((void)decode(bad), Exception);
    }
}

UNIT_TEST(MM8WeaponSlaying, OwnedSelectedNativeConsumers) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    const auto rules = mm8::decodeWeaponSlayingRules(mm8::Executable(data->read("mm8-rel.exe")));
    EXPECT_EQ(rules.branches[0].enchantment, 64);
    EXPECT_EQ(rules.branches[1].enchantment, 39);
    EXPECT_EQ(rules.branches[2].enchantment, 40);
    EXPECT_EQ(rules.branches[3].enchantment, 63);
    for (const auto &branch : rules.branches)
        for (auto [low, high] : branch.monsterRanges)
            for (bool main : {false, true}) {
                EXPECT_TRUE(mm8::weaponSlays(rules, 1, branch.enchantment, low, main));
                EXPECT_TRUE(mm8::weaponSlays(rules, 1, branch.enchantment, high, main));
            }
    EXPECT_TRUE(mm8::weaponSlays(rules, rules.branches[1].mainHandArtifact, 0, 28, false));
    EXPECT_TRUE(mm8::weaponSlays(rules, rules.branches[2].mainHandArtifact, 0, 70, true));
    EXPECT_FALSE(mm8::weaponSlays(rules, rules.branches[2].mainHandArtifact, 0, 70, false));
}
