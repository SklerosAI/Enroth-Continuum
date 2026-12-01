#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8SessionRng.h"

#include "Library/Random/MersenneTwisterRandomEngine.h"
#include "Library/Random/SequentialRandomEngine.h"

#include "Utility/Memory/Blob.h"

static GameplayRandomState advancedMtState() {
    MersenneTwisterRandomEngine local;
    local.seed(971);
    for (int i = 0; i < 117; i++)
        (void)local.random(10000);
    GameplayRandomState result;
    result.mtState = local.stateText();
    return result;
}

static Blob encodedRng(const GameplayRandomState &state) {
    Blob result;
    encodeMM8SessionRng(state, GameTitle::MM8, &result);
    return result;
}

static void changeWord(std::string *bytes, size_t offset, uint32_t value) {
    for (size_t i = 0; i < 4; i++)
        (*bytes)[offset + i] = static_cast<char>(value >> (8 * i));
}

UNIT_TEST(MM8SessionRng, MtRoundTripUsesExplicitWireTagsAndContinuesLocalEndpointWithoutDraws) {
    const auto state = advancedMtState();
    Blob bytes = encodedRng(state);
    EXPECT_EQ(bytes.str().substr(0, 4), "EC8G");
    EXPECT_EQ(bytes.str().substr(4, 4), std::string("\1\0\0\0", 4));
    EXPECT_EQ(bytes.str().substr(8, 4), std::string("\10\0\0\0", 4)); // Title8, never runtime ordinal2.
    EXPECT_EQ(bytes.str().substr(12, 4), std::string("\1\0\0\0", 4));
    EXPECT_EQ(bytes.str().substr(20, 4), std::string(4, '\0'));
    EXPECT_EQ(bytes.str().substr(24), state.mtState);
    GameplayRandomState decoded;
    decodeMM8SessionRng(bytes, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded, state);
    EXPECT_EQ(encodedRng(decoded).str(), bytes.str());
    MersenneTwisterRandomEngine source;
    MersenneTwisterRandomEngine resumed;
    source.restoreStateText(state.mtState);
    resumed.restoreStateText(decoded.mtState);
    validateMM8SessionRng(state, GameTitle::MM8);
    EXPECT_EQ(source.stateText(), state.mtState);
    for (int i = 0; i < 100; i++)
        EXPECT_EQ(resumed.random(77777), source.random(77777));
}

UNIT_TEST(MM8SessionRng, SequentialFullWidthIncludingWrapContinuesWithoutMtData) {
    for (uint32_t initial : {uint32_t(0), uint32_t(1), uint32_t(0x80000000), std::numeric_limits<uint32_t>::max()}) {
        GameplayRandomState state;
        state.type = RANDOM_ENGINE_SEQUENTIAL;
        state.sequentialState = initial;
        Blob bytes = encodedRng(state);
        EXPECT_EQ(bytes.size(), 24);
        EXPECT_EQ(bytes.str().substr(12, 4), std::string("\2\0\0\0", 4));
        EXPECT_EQ(bytes.str().substr(16, 4), std::string(4, '\0'));
        GameplayRandomState decoded;
        decodeMM8SessionRng(bytes, GameTitle::MM8, &decoded);
        EXPECT_EQ(decoded, state);
        SequentialRandomEngine source;
        SequentialRandomEngine resumed;
        source.restoreState(initial);
        resumed.restoreState(decoded.sequentialState);
        for (int i = 0; i < 17; i++)
            EXPECT_EQ(resumed.random(113), source.random(113));
    }
}

UNIT_TEST(MM8SessionRng, MalformedHeaderLengthShapeAndTrailingBytesNeverReplaceDestination) {
    const auto valid = advancedMtState();
    Blob original = encodedRng(valid);
    using Mutation = std::function<void(std::string *)>;
    const std::vector<Mutation> mutations = {
        [](auto *s) { s->clear(); },
        [](auto *s) { s->resize(23); },
        [](auto *s) { (*s)[0] = 'X'; },
        [](auto *s) { changeWord(s, 4, 0); },
        [](auto *s) { changeWord(s, 4, 2); },
        [](auto *s) { changeWord(s, 8, 7); },
        [](auto *s) { changeWord(s, 8, 2); },
        [](auto *s) { changeWord(s, 12, 0); },
        [](auto *s) { changeWord(s, 12, 3); },
        [](auto *s) { changeWord(s, 12, 2); }, // Sequential cannot retain the old MT payload.
        [](auto *s) { changeWord(s, 16, 0xFFFFFFFF); },
        [](auto *s) { changeWord(s, 16, 65537); },
        [](auto *s) { changeWord(s, 16, static_cast<uint32_t>(s->size() - 25)); },
        [](auto *s) { changeWord(s, 20, 1); },
        [](auto *s) { s->push_back('x'); },
        [](auto *s) { s->pop_back(); },
        [](auto *s) { (*s)[24] = 'x'; },
        [](auto *s) { s->append(65537, '0'); },
        [](auto *s) { s->push_back('x'); changeWord(s, 16, static_cast<uint32_t>(s->size() - 24)); },
    };
    GameplayRandomState destination;
    destination.type = RANDOM_ENGINE_SEQUENTIAL;
    destination.sequentialState = 0xABCDEF01;
    const auto before = destination;
    for (size_t i = 0; i < mutations.size(); i++) {
        SCOPED_TRACE(i);
        std::string malformed(original.str());
        mutations[i](&malformed);
        EXPECT_THROW(decodeMM8SessionRng(Blob::fromString(std::move(malformed)), GameTitle::MM8, &destination), std::exception);
        EXPECT_EQ(destination, before);
    }
    auto sequential = before;
    Blob seqBytes = encodedRng(sequential);
    std::string malformed(seqBytes.str());
    malformed.push_back('x');
    changeWord(&malformed, 16, 1);
    EXPECT_THROW(decodeMM8SessionRng(Blob::fromString(std::move(malformed)), GameTitle::MM8, &destination), std::exception);
    EXPECT_EQ(destination, before);
}

UNIT_TEST(MM8SessionRng, InvalidRuntimeShapesWidthsAndForeignTitlesCannotReplaceOutput) {
    const auto valid = advancedMtState();
    Blob output = Blob::fromString("untouched output");
    std::vector<GameplayRandomState> invalid;
    invalid.push_back(valid);
    invalid.back().sequentialState = 1;
    invalid.push_back(valid);
    invalid.back().mtState.clear();
    invalid.push_back(valid);
    invalid.back().mtState = "not an MT state";
    invalid.push_back(valid);
    invalid.back().mtState.append(" junk");
    invalid.push_back(valid);
    invalid.back().mtState.assign(65537, '0');
    invalid.push_back(valid);
    invalid.back().mtState.assign(65536, '0');
    invalid.push_back(valid);
    invalid.back().type = RANDOM_ENGINE_SEQUENTIAL;
    invalid.push_back(valid);
    invalid.back().type = static_cast<RandomEngineType>(77);
    for (const auto &state : invalid) {
        EXPECT_THROW(validateMM8SessionRng(state, GameTitle::MM8), std::exception);
        EXPECT_THROW(encodeMM8SessionRng(state, GameTitle::MM8, &output), std::exception);
        EXPECT_EQ(output.str(), "untouched output");
    }
    GameplayRandomState decoded = valid;
    Blob bytes = encodedRng(valid);
    for (GameTitle foreign : {GameTitle::MM6, GameTitle::MM7, static_cast<GameTitle>(77)}) {
        EXPECT_THROW(validateMM8SessionRng(valid, foreign), std::exception);
        EXPECT_THROW(encodeMM8SessionRng(valid, foreign, &output), std::exception);
        EXPECT_THROW(decodeMM8SessionRng(bytes, foreign, &decoded), std::exception);
        EXPECT_EQ(decoded, valid);
        EXPECT_EQ(output.str(), "untouched output");
    }
}

UNIT_TEST(MM8SessionRng, DestinationOwnedInputAndOutputViewsAreSafeDuringPublication) {
    const auto valid = advancedMtState();
    GameplayRandomState destination;
    destination.mtState = std::string(encodedRng(valid).str());
    Blob aliased = Blob::view(destination.mtState);
    decodeMM8SessionRng(aliased, GameTitle::MM8, &destination);
    EXPECT_EQ(destination, valid); // Input storage belonged to the string replaced at final publication.
    Blob output = Blob::view(destination.mtState);
    encodeMM8SessionRng(destination, GameTitle::MM8, &output);
    EXPECT_EQ(destination, valid);
    GameplayRandomState decoded;
    decodeMM8SessionRng(output, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded, valid);
}

UNIT_TEST(MM8SessionRng, ValidNoncanonicalMtWhitespaceIsPreservedInsteadOfReserialized) {
    auto state = advancedMtState();
    state.mtState.append(" \n\t");
    const std::string original = state.mtState;
    Blob bytes = encodedRng(state);
    GameplayRandomState decoded;
    decodeMM8SessionRng(bytes, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded.mtState, original);
    EXPECT_EQ(bytes.str().substr(24), original);
    EXPECT_EQ(encodedRng(decoded).str(), bytes.str());
}
