#include <array>
#include <climits>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Currency.h"
#include "Engine/Party.h"

UNIT_TEST(MM8Currency, AllNativeWordsRoundTripTheUnchangedSignedStorage) {
    static_assert(sizeof(Party::uNumGold) == 4 && sizeof(Party::uNumGoldInBank) == 4);
    for (uint32_t word : {0u, uint32_t{INT_MAX}, 0x80000000u, UINT32_MAX}) {
        EXPECT_EQ(mm8::currencyBits(mm8::currencyStorage(word)), word);
        EXPECT_EQ(mm8::currencyBalance(mm8::currencyStorage(word)), int64_t{word});
        EXPECT_EQ(mm8::currencyWord(int64_t{word}), word);
    }
    EXPECT_EQ(mm8::currencyWord(-1), UINT32_MAX);
    EXPECT_EQ(mm8::currencyWord(INT64_MIN), 0u);
    EXPECT_EQ(mm8::currencyWord(INT64_MAX), UINT32_MAX);
    EXPECT_EQ(mm8::currencyWord(int64_t{UINT32_MAX} + 8), 7u);
}

UNIT_TEST(MM8Currency, NativeAdditionAndGenericTakeHaveDistinctWrapAndSaturationPolicies) {
    EXPECT_EQ(mm8::addCurrency(INT_MAX, 1), 0x80000000u);
    EXPECT_EQ(mm8::addCurrency(UINT32_MAX, 1), 0u);
    EXPECT_EQ(mm8::addCurrency(UINT32_MAX, UINT32_MAX), UINT32_MAX - 1);
    EXPECT_EQ(mm8::takeCurrency(0x80000000, 1), uint32_t{INT_MAX});
    EXPECT_EQ(mm8::takeCurrency(UINT32_MAX, UINT32_MAX), 0u);
    EXPECT_EQ(mm8::takeCurrency(100, 101), 0u);
    EXPECT_EQ(mm8::takeCurrency(0x80000000, UINT32_MAX), 0u);
    EXPECT_EQ(mm8::takeCurrency(UINT32_MAX, 0), UINT32_MAX);
}

UNIT_TEST(MM8Currency, EventCompareIsSignedWhileInsufficientSubtractDoesNotMutate) {
    EXPECT_FALSE(mm8::compareCurrency(0x80000000, 0));
    EXPECT_FALSE(mm8::compareCurrency(UINT32_MAX, 1));
    EXPECT_TRUE(mm8::compareCurrency(0, UINT32_MAX));
    EXPECT_TRUE(mm8::compareCurrency(UINT32_MAX, 0x80000000));
    EXPECT_TRUE(mm8::compareCurrency(0x80000000, 0x80000000));
    EXPECT_EQ(mm8::subtractEventCurrency(UINT32_MAX, 0x80000000), uint32_t{INT_MAX});
    EXPECT_EQ(mm8::subtractEventCurrency(0x80000000, 0x80000000), 0u);
    EXPECT_FALSE(mm8::subtractEventCurrency(0x80000000, UINT32_MAX));
    EXPECT_FALSE(mm8::subtractEventCurrency(0, 1));
    EXPECT_EQ(mm8::subtractEventCurrency(UINT32_MAX, 0), UINT32_MAX);
}

UNIT_TEST(MM8Currency, DecimalBankInputKeepsNativeWordOverflowSignAndStoppingRules) {
    for (auto [text, value] : std::array<std::pair<std::string_view, uint32_t>, 11>{{
        {"0", 0}, {"2147483647", INT_MAX}, {"2147483648", 0x80000000}, {"4294967295", UINT32_MAX},
        {"4294967296", 0}, {"9999999999", 1410065407}, {" \t\n\v\f\r-1", UINT32_MAX},
        {"+2147483648tail", 0x80000000}, {"-4294967295", 1}, {"no digits", 0}, {"12 34", 12}}})
        EXPECT_EQ(mm8::parseBankCurrency(text), value) << text;
}

UNIT_TEST(MM8Currency, BankClampsUnsignedSourceAndWrapsDestinationWithoutSignedGate) {
    const auto high = mm8::transferCurrency(0x80000000, 0x80000000, 0x80000000);
    EXPECT_EQ(high.source, 0u);
    EXPECT_EQ(high.destination, 0u);
    EXPECT_EQ(high.amount, 0x80000000u);
    EXPECT_FALSE(high.clamped);
    const auto clamped = mm8::transferCurrency(5, UINT32_MAX, 0x80000000);
    EXPECT_EQ(clamped.source, 0u);
    EXPECT_EQ(clamped.destination, 4u);
    EXPECT_EQ(clamped.amount, 5u);
    EXPECT_TRUE(clamped.clamped);
    const auto zero = mm8::transferCurrency(UINT32_MAX, UINT32_MAX, mm8::parseBankCurrency("4294967296"));
    EXPECT_EQ(zero.source, UINT32_MAX);
    EXPECT_EQ(zero.destination, UINT32_MAX);
    EXPECT_EQ(zero.amount, 0u);
    EXPECT_FALSE(zero.clamped);
    EXPECT_EQ(mm8::totalCurrency(UINT32_MAX, UINT32_MAX), UINT32_MAX - 1);
    EXPECT_EQ(mm8::totalCurrency(0x80000000, 0x80000000), 0u);
}

UNIT_TEST(MM8Currency, RandomGoldReproducesSignedDivisorLawFromExactlyOneFifteenBitSample) {
    for (int32_t divisor : {1, 2, 17, INT_MAX, -1, -2, -17, INT_MIN}) {
        for (uint32_t sample : {0u, 1u, 32767u}) {
            const uint64_t magnitude = divisor < 0 ? -int64_t{divisor} : int64_t{divisor};
            EXPECT_EQ(mm8::randomCurrencyResult(divisor, sample, false), sample % magnitude + 1);
        }
    }
    EXPECT_EQ(mm8::randomCurrencyResult(INT_MIN, 32767, false), 32768u);
    EXPECT_EQ(mm8::randomCurrencyResult(0, 32767, true), 1u);
    EXPECT_FALSE(mm8::randomCurrencyResult(0, 0, false));
    EXPECT_FALSE(mm8::randomCurrencyResult(1, 32768, true));
}

UNIT_TEST(MM8Currency, LegacySettersKeepTheOriginalSignedParameterConversionAndClamp) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        auto party = std::make_unique<Party>();
        party->pCharacters.configureForTitle(title);
        for (auto [argument, expected] : std::array<std::pair<int64_t, int>, 6>{{
            {0, 0}, {INT_MAX, INT_MAX}, {int64_t{INT_MAX} + 1, 0}, {UINT32_MAX, 0},
            {int64_t{UINT32_MAX} + 8, 7}, {-1, 0}}}) {
            party->SetGold(argument, true);
            party->SetBankGold(argument);
            EXPECT_EQ(party->uNumGold, expected);
            EXPECT_EQ(party->uNumGoldInBank, expected);
        }
    }
    auto native = std::make_unique<Party>();
    native->pCharacters.configureForTitle(GameTitle::MM8);
    native->SetGold(UINT32_MAX, true);
    native->SetBankGold(0x80000000);
    EXPECT_EQ(mm8::currencyBits(native->uNumGold), UINT32_MAX);
    EXPECT_EQ(mm8::currencyBits(native->uNumGoldInBank), 0x80000000u);
}
