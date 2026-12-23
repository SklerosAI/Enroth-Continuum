#include "MM8SessionRng.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/MM8/MM8SessionCompatibility.h"

#include "Library/Random/MersenneTwisterRandomEngine.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "Utility/AcceptanceRed.h"

static constexpr size_t headerSize = 24;
static constexpr size_t maximumMtText = 64 * 1024;
static constexpr uint32_t wireVersion = 1;
static constexpr uint32_t wireTitle = 8;
static constexpr uint32_t wireMt = 1;
static constexpr uint32_t wireSequential = 2;

static void requireMM8(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 gameplay RNG leaf requires the MM8 title");
}

static uint32_t readRngWord(const unsigned char *bytes) {
    uint32_t result = 0;
    for (size_t i = 0; i < 4; i++)
        result |= static_cast<uint32_t>(bytes[i]) << (8 * i);
    return result;
}

static void writeRngWord(char *bytes, uint32_t value) {
    for (size_t i = 0; i < 4; i++)
        bytes[i] = static_cast<char>(value >> (8 * i));
}

void validateMM8SessionRng(const GameplayRandomState &state, GameTitle title) {
    requireMM8(title);
    if (state.type == RANDOM_ENGINE_MERSENNE_TWISTER) {
        if (state.sequentialState != 0 || state.mtState.empty() || state.mtState.size() > maximumMtText)
            throw Exception("Invalid MM8 Mersenne Twister state shape");
        MersenneTwisterRandomEngine local;
        local.restoreStateText(state.mtState);
    } else if (state.type == RANDOM_ENGINE_SEQUENTIAL) {
        if (!state.mtState.empty())
            throw Exception("MM8 sequential state contains Mersenne Twister data");
    } else {
        throw Exception("Unsupported MM8 gameplay RNG type");
    }
}

void encodeMM8SessionRng(const GameplayRandomState &state, GameTitle title, Blob *dst) {
    validateMM8SessionRng(state, title);
    std::string bytes(headerSize, '\0');
    bytes.replace(0, 4, "EC8G");
    writeRngWord(bytes.data() + 4, wireVersion);
    writeRngWord(bytes.data() + 8, wireTitle);
    writeRngWord(bytes.data() + 12, state.type == RANDOM_ENGINE_MERSENNE_TWISTER ? wireMt : wireSequential);
    writeRngWord(bytes.data() + 16, static_cast<uint32_t>(state.mtState.size()));
    writeRngWord(bytes.data() + 20, state.sequentialState);
    bytes.append(state.mtState);
    *dst = Blob::fromString(std::move(bytes));
}

void decodeMM8SessionRng(const Blob &src, GameTitle title, GameplayRandomState *dst) {
    requireMM8(title);
    if (src.size() < headerSize || src.size() > headerSize + maximumMtText || src.str().substr(0, 4) != "EC8G")
        throw Exception("Invalid MM8 gameplay RNG leaf header or size");
    const auto *bytes = static_cast<const unsigned char *>(src.data());
    const uint32_t version = readRngWord(bytes + 4);
    if (version == 0 || readRngWord(bytes + 8) != wireTitle)
        throw Exception("Invalid MM8 gameplay RNG leaf version or title");
    if (version != wireVersion && acceptanceRed("future-rng"))
        throw Exception("Invalid MM8 gameplay RNG leaf version");
    if (version != wireVersion)
        throw mm8::SessionCompatibilityError("MM8 save needs a newer gameplay RNG reader");
    const uint32_t type = readRngWord(bytes + 12);
    const uint32_t length = readRngWord(bytes + 16);
    if (length > maximumMtText || length != src.size() - headerSize)
        throw Exception("MM8 gameplay RNG text length differs from its exact payload");
    GameplayRandomState staged;
    if (type == wireMt)
        staged.type = RANDOM_ENGINE_MERSENNE_TWISTER;
    else if (type == wireSequential)
        staged.type = RANDOM_ENGINE_SEQUENTIAL;
    else
        throw Exception("Unsupported MM8 gameplay RNG wire type");
    staged.sequentialState = readRngWord(bytes + 20);
    staged.mtState.assign(src.str().substr(headerSize));
    validateMM8SessionRng(staged, title);
    static_assert(std::is_nothrow_move_assignable_v<GameplayRandomState>);
    *dst = std::move(staged);
}
