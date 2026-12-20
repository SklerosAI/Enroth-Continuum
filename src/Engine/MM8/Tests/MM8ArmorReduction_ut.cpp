#include <array>
#include <bit>
#include <climits>
#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ArmorReduction.h"
#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

static constexpr uint32_t start = 0x480000;

static void word(std::string *bytes, uint32_t address, uint32_t value, int width = 4) {
    for (int i = 0; i < width; ++i)
        bytes->at(address - start + i) = static_cast<char>(value >> (8 * i));
}

static std::string synthetic() {
    std::string bytes(0x4EB000 - start, '\0');
    for (auto [instruction, coefficient, bits] : std::array<std::array<uint32_t, 3>, 2>{{
        {0x48EA73, 0x4EA508, 0x3E800000}, {0x48EA8F, 0x4EA898, 0x3F400000}}}) {
        word(&bytes, instruction, 0x0DD8, 2);
        word(&bytes, instruction + 2, coefficient);
        word(&bytes, coefficient, bits);
    }
    return bytes;
}

static mm8::ArmorReductionRules decode(std::string bytes) {
    return mm8::decodeArmorReductionRules(mm8::Executable(makeSyntheticPe(
        0x38A317B0, 0xC1D000, start, Blob::fromString(std::move(bytes)), 0x4EB000 - start)));
}

UNIT_TEST(MM8ArmorReduction, SuppliedOperandsTruncateBothSignsAcrossSignedDamageEndpoints) {
    const auto rules = decode(synthetic());
    for (int damage : {INT_MIN, INT_MIN + 1, -30001, -3, -1, 0, 1, 3, 64, 65, 30000, INT_MAX}) {
        EXPECT_EQ(mm8::applyArmorDamageReduction(damage, rules.plate), damage / 4);
        EXPECT_EQ(mm8::applyArmorDamageReduction(damage, rules.chain), int64_t{damage} * 3 / 4);
    }
    auto bytes = synthetic();
    word(&bytes, 0x4EA508, 0x3F800000);
    const auto identity = decode(bytes);
    EXPECT_EQ(mm8::applyArmorDamageReduction(INT_MIN, identity.plate), INT_MIN);
    EXPECT_EQ(mm8::applyArmorDamageReduction(INT_MAX, identity.plate), INT_MAX);
}

UNIT_TEST(MM8ArmorReduction, RefusesMalformedInstructionsCoefficientsAndUnpreparedFactors) {
    const auto bytes = synthetic();
    for (auto [address, value, width] : std::array<std::array<uint32_t, 3>, 7>{{
        {0x48EA73, 0, 1}, {0x48EA8F, 0, 1}, {0x4EA508, 0, 4}, {0x4EA508, 0xBF000000, 4},
        {0x4EA898, 0x7FC00000, 4}, {0x4EA898, 0x3FC00000, 4}, {0x4EA898, 1, 4}}}) {
        auto bad = bytes;
        word(&bad, address, value, width);
        EXPECT_THROW((void)decode(bad), Exception);
    }
    for (const auto &factor : {mm8::ArmorDamageFraction{}, mm8::ArmorDamageFraction{1, 24},
        mm8::ArmorDamageFraction{0xFFFFFF, 23}, mm8::ArmorDamageFraction{0x800000, 64}})
        EXPECT_THROW((void)mm8::applyArmorDamageReduction(INT_MAX, factor), Exception);
}

UNIT_TEST(MM8ArmorReduction, SelectedOriginalPreservesNativeChainApproximationAndMaximumMonsterDice) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::Executable exe(data->read("mm8-rel.exe"));
    const auto rules = mm8::decodeArmorReductionRules(exe);
    const float plate = std::bit_cast<float>(exe.u32(exe.u32(0x48EA75)));
    const float chain = std::bit_cast<float>(exe.u32(exe.u32(0x48EA91)));
    for (int damage = 0; damage <= 255 * 255 + 255; ++damage) {
        EXPECT_EQ(mm8::applyArmorDamageReduction(damage, rules.plate), static_cast<int>(static_cast<double>(damage) * plate));
        EXPECT_EQ(mm8::applyArmorDamageReduction(damage, rules.chain), static_cast<int>(static_cast<double>(damage) * chain));
    }
    EXPECT_EQ(mm8::applyArmorDamageReduction(65, rules.plate), 32);
    EXPECT_EQ(mm8::applyArmorDamageReduction(65, rules.chain), 43);
    EXPECT_EQ(mm8::applyArmorDamageReduction(30000, rules.chain), 20001);
    EXPECT_EQ(mm8::applyArmorDamageReduction(-30000, rules.chain), -20001);
    EXPECT_EQ(mm8::applyArmorDamageReduction(255 * 255 + 255, rules.chain), 43522);
}
