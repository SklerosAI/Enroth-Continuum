#pragma once

#include <bit>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mm8 {

/** Native DWORD operations use the original bits independently of the signed Party storage ABI. */
constexpr uint32_t currencyWord(int64_t value) { return static_cast<uint32_t>(value); }
constexpr uint32_t currencyBits(int32_t storage) { return std::bit_cast<uint32_t>(storage); }
constexpr int32_t currencyStorage(uint32_t bits) { return std::bit_cast<int32_t>(bits); }
constexpr int64_t currencyBalance(int32_t storage) { return currencyBits(storage); }
constexpr uint32_t addCurrency(uint32_t balance, uint32_t amount) { return balance + amount; }
constexpr uint32_t takeCurrency(uint32_t balance, uint32_t amount) { return amount <= balance ? balance - amount : 0; }

/** EVT Compare is signed, unlike service affordability and EVT Subtract. */
constexpr bool compareCurrency(uint32_t balance, uint32_t operand) {
    return currencyStorage(balance) >= currencyStorage(operand);
}

constexpr std::optional<uint32_t> subtractEventCurrency(uint32_t balance, uint32_t amount) {
    return amount <= balance ? std::optional<uint32_t>(balance - amount) : std::nullopt;
}

/** The original decimal parser accumulates/negates modulo2^32 and stops at the first non-digit. */
uint32_t parseBankCurrency(std::string_view text);

/** A single portable-endpoint15-bit sample follows the native signed IDIV law. Zero Set/Sub are undefined. */
constexpr std::optional<uint32_t> randomCurrencyResult(int32_t divisor, uint32_t sample, bool adding) {
    if (sample >= 32768)
        return std::nullopt;
    if (!divisor) {
        if (!adding)
            return std::nullopt;
        divisor = 1;
    }
    const uint64_t magnitude = divisor < 0 ? -int64_t{divisor} : int64_t{divisor};
    return static_cast<uint32_t>(sample % magnitude) + 1;
}

struct CurrencyTransfer {
    uint32_t source;
    uint32_t destination;
    uint32_t amount;
    bool clamped;
};

constexpr CurrencyTransfer transferCurrency(uint32_t source, uint32_t destination, uint32_t requested) {
    const uint32_t amount = requested < source ? requested : source;
    return {source - amount, destination + amount, amount, requested > source};
}

/** The funds tooltip adds the original two DWORDs, not a wider mathematical total. */
constexpr uint32_t totalCurrency(uint32_t carried, uint32_t bank) { return carried + bank; }

} // namespace mm8
