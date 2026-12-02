#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8ClassFormState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8ClassFormState wireClassForms() {
    return {{{"mm8:roster-0", 0, std::nullopt}, {"example:retained", 2, mm8::ClassFormRef{"example:dragoon", UINT32_MAX}}}};
}

static void patchClassFormWord(std::string *bytes, size_t offset, uint32_t word, size_t width = 4) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>(word >> (i * 8));
}

UNIT_TEST(MM8ClassFormState, CanonicalRowsSeparateNativeIdentityFromCustomFormAndRetainFullVersion) {
    const auto original = wireClassForms();
    Blob first;
    encodeMM8ClassFormState(original, GameTitle::MM8, &first);
    auto reordered = original;
    std::ranges::reverse(reordered.characters);
    Blob second;
    encodeMM8ClassFormState(reordered, GameTitle::MM8, &second);
    EXPECT_EQ(first.str(), second.str());
    EXPECT_EQ(first.str().substr(0, 4), "EC8L");
    EXPECT_EQ(static_cast<uint8_t>(first.str()[4]), 1);
    EXPECT_EQ(static_cast<uint8_t>(first.str()[8]), 8);
    // The custom row sorts first. Its full version is distinct from the format's version1.
    for (size_t offset = 24; offset < 28; ++offset)
        EXPECT_EQ(static_cast<uint8_t>(first.str()[offset]), 255);
    MM8ClassFormState decoded;
    decodeMM8ClassFormState(first, GameTitle::MM8, &decoded);
    std::ranges::sort(reordered.characters, {}, &MM8ClassFormBinding::instanceId);
    EXPECT_EQ(decoded, reordered);
    EXPECT_TRUE(decoded.characters[0].form);
    EXPECT_FALSE(decoded.characters[1].form);
    EXPECT_EQ(original, wireClassForms());
}

UNIT_TEST(MM8ClassFormState, AllTruncationsHugeCountsAndUnsupportedWireRefuseAtomically) {
    Blob encoded;
    encodeMM8ClassFormState(wireClassForms(), GameTitle::MM8, &encoded);
    const std::string baseline(encoded.str());
    MM8ClassFormState output = wireClassForms();
    for (size_t length = 0; length < baseline.size(); ++length) {
        EXPECT_THROW(decodeMM8ClassFormState(Blob::view(baseline.substr(0, length)), GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output, wireClassForms());
    }
    std::vector<std::string> malformed = {baseline + "trailing", std::string(1024 * 1024 + 1, '\0')};
    for (const auto [offset, value] : std::array<std::pair<size_t, uint32_t>, 11>{{
        {0, 0}, {4, 2}, {8, 7}, {12, 1}, {16, 0}, {16, UINT32_MAX}, {20, 129}, {24, 0},
        {28, 16}, {28, UINT32_MAX}, {32, 2}
    }}) {
        malformed.push_back(baseline);
        patchClassFormWord(&malformed.back(), offset, value);
    }
    // A native row cannot carry a custom ID/version under kind0; a custom row cannot omit its ID.
    malformed.push_back(baseline);
    patchClassFormWord(&malformed.back(), 32, 0);
    malformed.push_back(baseline);
    patchClassFormWord(&malformed.back(), 22, 0, 2);
    for (const auto &bytes : malformed) {
        EXPECT_THROW(decodeMM8ClassFormState(Blob::view(bytes), GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output, wireClassForms());
    }
    EXPECT_THROW(decodeMM8ClassFormState(encoded, GameTitle::MM7, &output), Exception);
    EXPECT_EQ(output, wireClassForms());
}

UNIT_TEST(MM8ClassFormState, SharedIdentityLimitsAndInvalidTypedRowsPreserveEncodedOutput) {
    auto boundary = wireClassForms();
    boundary.characters[1].instanceId = "x:" + std::string(126, 'a');
    boundary.characters[1].form->id = "y:" + std::string(126, 'b');
    Blob encoded;
    encodeMM8ClassFormState(boundary, GameTitle::MM8, &encoded);
    MM8ClassFormState restored;
    decodeMM8ClassFormState(encoded, GameTitle::MM8, &restored);
    EXPECT_TRUE(std::ranges::find(restored.characters, boundary.characters[1]) != restored.characters.end());

    std::vector<MM8ClassFormState> invalid;
    for (const std::string &id : std::vector<std::string>{"", "no-namespace", "Upper:key", "x:1key", "x:a:b", "x:a/b",
                                                        std::string("x:a\0tail", 8), "x:" + std::string(127, 'a'), "x:\xC3\xA9"}) {
        invalid.push_back(wireClassForms());
        invalid.back().characters[0].instanceId = id;
    }
    invalid.push_back({});
    invalid.push_back(wireClassForms());
    invalid.back().characters[1].instanceId = invalid.back().characters[0].instanceId;
    invalid.push_back(wireClassForms());
    invalid.back().characters[1].form->id = "mm8:claimed-native-form";
    invalid.push_back(wireClassForms());
    invalid.back().characters[1].form->version = 0;
    for (int shadow : {-1, 16}) {
        invalid.push_back(wireClassForms());
        invalid.back().characters[0].nativeShadow = shadow;
    }
    Blob output = Blob::fromString("unchanged owner");
    for (const auto &state : invalid) {
        EXPECT_THROW(encodeMM8ClassFormState(state, GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output.str(), "unchanged owner");
    }
    EXPECT_THROW(encodeMM8ClassFormState(boundary, GameTitle::MM6, &output), Exception);
    EXPECT_EQ(output.str(), "unchanged owner");
}

UNIT_TEST(MM8ClassFormState, DuplicateWireInstancesRefuseAndAliasedSourceHasOwnedStrings) {
    MM8ClassFormState state = {{{"example:a", 1, std::nullopt}, {"example:b", 2, std::nullopt}}};
    Blob encoded;
    encodeMM8ClassFormState(state, GameTitle::MM8, &encoded);
    std::string duplicate(encoded.str());
    const size_t secondId = 20 + 16 + state.characters[0].instanceId.size() + 16;
    duplicate.replace(secondId, state.characters[1].instanceId.size(), state.characters[0].instanceId);
    auto output = wireClassForms();
    EXPECT_THROW(decodeMM8ClassFormState(Blob::view(duplicate), GameTitle::MM8, &output), Exception);
    EXPECT_EQ(output, wireClassForms());

    // Decode's input deliberately aliases a destination string that successful publication destroys.
    output.characters[0].instanceId = encoded.str();
    Blob aliased = Blob::view(output.characters[0].instanceId);
    decodeMM8ClassFormState(aliased, GameTitle::MM8, &output);
    EXPECT_EQ(output, state);
    std::string mutableSource(encoded.str());
    decodeMM8ClassFormState(Blob::view(mutableSource), GameTitle::MM8, &output);
    std::ranges::fill(mutableSource, '\0');
    EXPECT_EQ(output, state);
}

UNIT_TEST(MM8ClassFormState, AggregateByteLimitRefusesIndividuallyRepresentableRows) {
    MM8ClassFormState large;
    for (int index = 0; index < 5000; ++index) {
        std::string id = "example:instance-" + std::to_string(index) + "-";
        id.append(128 - id.size(), 'a');
        large.characters.push_back({std::move(id), 15, mm8::ClassFormRef{"example:" + std::string(120, 'b'), 1}});
    }
    Blob output = Blob::fromString("prior bytes");
    EXPECT_THROW(encodeMM8ClassFormState(large, GameTitle::MM8, &output), Exception);
    EXPECT_EQ(output.str(), "prior bytes");
}

static mm8::ClassFormNativeContext syntheticClassContext() {
    mm8::ClassFormNativeContext result;
    result.effectiveRankCaps.fill(63);
    for (size_t i = 0; i < result.names.size(); ++i) {
        result.names[i] = "Synthetic native " + std::to_string(i);
        for (auto &stat : result.classes.startingStats[i])
            stat = {10, 25, 1, 1};
    }
    return result;
}

static mm8::ClassFormCatalog syntheticClassCatalog(bool custom = true) {
    const auto native = syntheticClassContext();
    const mm8::ClassFormCatalog nativeOnly(GameTitle::MM8, native, {});
    if (!custom)
        return nativeOnly;
    mm8::ClassFormDefinition definition;
    definition.identity = {2, mm8::ClassFormRef{"example:dragoon", 7}};
    definition.rules = nativeOnly.resolve(2).rules;
    definition.rules.name = "Synthetic Dragoon";
    return mm8::ClassFormCatalog(GameTitle::MM8, native, std::array{definition});
}

static MM8ForkContext retainedClassInstances(bool extra = true) {
    auto bindings = makeMM8NativeForkContext().bindings();
    if (extra) {
        bindings.push_back({"example:retained-a", "example:recruit", 4, 50});
        bindings.push_back({"example:retained-b", "example:recruit", 4, 51});
    }
    return MM8ForkContext(GameTitle::MM8, bindings);
}

static std::vector<MM8ClassFormBodyBinding> retainedClassBodies(const MM8ForkContext &instances) {
    std::vector<MM8ClassFormBodyBinding> result;
    for (const auto &instance : instances.bindings()) {
        const int shadow = instance.rosterIndex == 0 || instance.rosterIndex == 50 ? 2 : static_cast<int>(instance.rosterIndex % 16);
        result.push_back({instance.instanceId, shadow});
    }
    return result;
}

static MM8ClassFormState retainedClassState(const MM8ForkContext &instances) {
    MM8ClassFormState state;
    const auto bodies = retainedClassBodies(instances);
    for (size_t i = 0; i < instances.bindings().size(); ++i) {
        MM8ClassFormBinding row{bodies[i].instanceId, bodies[i].nativeShadow, std::nullopt};
        if (instances.bindings()[i].rosterIndex == 0 || instances.bindings()[i].rosterIndex == 50)
            row.form = mm8::ClassFormRef{"example:dragoon", 7};
        state.characters.push_back(std::move(row));
    }
    return state;
}

UNIT_TEST(MM8ClassFormState, CompleteNativeAndAdditionalIdentitiesUseSavedBindingsAndCopiedDefinitions) {
    auto catalog = syntheticClassCatalog();
    const auto instances = retainedClassInstances();
    auto bodies = retainedClassBodies(instances);
    const MM8ClassFormStateContext context(GameTitle::MM8, instances, bodies, catalog);
    const auto original = retainedClassState(instances);
    auto state = original;
    std::ranges::reverse(state.characters);
    EXPECT_NO_THROW(validateMM8ClassFormState(state, context));
    Blob encoded;
    encodeMM8ClassFormState(state, GameTitle::MM8, &encoded);
    MM8ClassFormState decoded;
    readMM8ClassFormOwner(&encoded, true, GameTitle::MM8, context, &decoded);
    EXPECT_EQ(decoded, original);
    EXPECT_EQ(decoded.characters.size(), 52);
    const auto native = std::ranges::find(decoded.characters, "mm8:roster-2", &MM8ClassFormBinding::instanceId);
    ASSERT_NE(native, decoded.characters.end());
    EXPECT_EQ(native->nativeShadow, 2);
    EXPECT_FALSE(native->form); // A registered form sharing this shadow must not replace explicit native identity.

    // Neither later manifest/default changes nor caller-owned body buffers can rewrite the frozen domain.
    bodies[0].nativeShadow = 15;
    bodies[0].instanceId = "example:replacement";
    catalog = syntheticClassCatalog(false);
    EXPECT_NO_THROW(validateMM8ClassFormState(decoded, context));
    EXPECT_EQ(context.catalog().resolve(2, mm8::ClassFormRef{"example:dragoon", 7}).rules.name, "Synthetic Dragoon");
    EXPECT_EQ(state.characters.front(), original.characters.back());
}

UNIT_TEST(MM8ClassFormState, MissingRowsOrphansDefinitionsVersionsAndBothShadowsRefuseBeforePublication) {
    const auto instances = retainedClassInstances();
    const auto bodies = retainedClassBodies(instances);
    const MM8ClassFormStateContext context(GameTitle::MM8, instances, bodies, syntheticClassCatalog());
    const auto original = retainedClassState(instances);
    std::vector<MM8ClassFormState> invalid;
    invalid.push_back(original);
    invalid.back().characters.pop_back();
    invalid.push_back(original);
    invalid.back().characters.back().instanceId = "example:unretained";
    invalid.push_back(original);
    invalid.back().characters.front().form = mm8::ClassFormRef{"example:missing-form", 7};
    invalid.push_back(original);
    invalid.back().characters.front().form = mm8::ClassFormRef{"example:dragoon", 8};
    invalid.push_back(original);
    invalid.back().characters.back().form = mm8::ClassFormRef{"example:dragoon", 7}; // Definition shadow2 != actual body.
    invalid.push_back(original);
    invalid.back().characters.back().nativeShadow ^= 1; // Saved shadow != actual decoded body shadow.
    MM8ClassFormState output = original;
    for (const auto &state : invalid) {
        Blob encoded;
        encodeMM8ClassFormState(state, GameTitle::MM8, &encoded);
        EXPECT_THROW(validateMM8ClassFormState(state, context), Exception);
        EXPECT_THROW(readMM8ClassFormOwner(&encoded, true, GameTitle::MM8, context, &output), Exception);
        EXPECT_EQ(output, original);
    }
    const MM8ClassFormStateContext missingProvider(GameTitle::MM8, instances, bodies, syntheticClassCatalog(false));
    EXPECT_THROW(validateMM8ClassFormState(original, missingProvider), Exception);
}

UNIT_TEST(MM8ClassFormState, RequiredOwnerPairingRefusesMissingOrUndeclaredStateAndAbsenceDoesNotInferDefaults) {
    const auto instances = retainedClassInstances(false);
    const MM8ClassFormStateContext context(GameTitle::MM8, instances, retainedClassBodies(instances), syntheticClassCatalog());
    const auto original = retainedClassState(instances);
    Blob encoded;
    encodeMM8ClassFormState(original, GameTitle::MM8, &encoded);
    MM8ClassFormState output = original;
    EXPECT_THROW(readMM8ClassFormOwner(nullptr, true, GameTitle::MM8, context, &output), Exception);
    EXPECT_EQ(output, original);
    EXPECT_THROW(readMM8ClassFormOwner(&encoded, false, GameTitle::MM8, context, &output), Exception);
    EXPECT_EQ(output, original);
    EXPECT_THROW(readMM8ClassFormOwner(&encoded, true, GameTitle::MM7, context, &output), Exception);
    EXPECT_EQ(output, original);
    readMM8ClassFormOwner(nullptr, false, GameTitle::MM8, context, &output);
    EXPECT_TRUE(output.characters.empty()); // No custom assignment inferred from catalog/native shadow.
    readMM8ClassFormOwner(&encoded, true, GameTitle::MM8, context, &output);
    EXPECT_EQ(output, original);
    output.characters[0].instanceId = encoded.str();
    const Blob aliased = Blob::view(output.characters[0].instanceId);
    readMM8ClassFormOwner(&aliased, true, GameTitle::MM8, context, &output);
    EXPECT_EQ(output, original);
}

UNIT_TEST(MM8ClassFormState, ContextRequiresCompleteUniqueDenseBodyDomainAndNativeClasses) {
    const auto catalog = syntheticClassCatalog();
    const auto instances = retainedClassInstances();
    const auto original = retainedClassBodies(instances);
    auto bodies = original;
    bodies.pop_back();
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM8, instances, bodies, catalog), Exception);
    bodies = original;
    bodies.back() = bodies.front();
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM8, instances, bodies, catalog), Exception);
    bodies = original;
    bodies.back().instanceId = "example:orphan";
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM8, instances, bodies, catalog), Exception);
    bodies = original;
    bodies.back().nativeShadow = 16;
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM8, instances, bodies, catalog), Exception);
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM6, instances, original, catalog), Exception);

    auto sparse = instances.bindings();
    const auto extra = std::ranges::find(sparse, size_t{50}, &MM8ForkCharacterBinding::rosterIndex);
    ASSERT_NE(extra, sparse.end());
    extra->rosterIndex = 999;
    const MM8ForkContext sparseInstances(GameTitle::MM8, sparse);
    EXPECT_THROW(MM8ClassFormStateContext(GameTitle::MM8, sparseInstances, original, catalog), Exception);
}
