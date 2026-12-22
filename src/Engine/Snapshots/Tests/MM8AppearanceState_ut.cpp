#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8AppearanceState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace {
mm8::AppearanceSelection choice(std::string name = "test:hero", uint32_t version = UINT32_MAX) {
    return {{std::move(name), version}, {"test:rig", 7}};
}

MM8AppearanceState wireLooks() {
    return {{{"mm8:roster-0", {4, std::nullopt}, {8, choice("test:previous", 2)}},
             {"test:inactive", {6, choice()}, {0, std::nullopt}}}};
}

void patch(std::string *bytes, size_t offset, uint32_t value, size_t width = 4) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>(value >> (8 * i));
}

struct Domain {
    std::vector<MM8ForkCharacterBinding> instances = makeMM8NativeForkContext().bindings();
    std::vector<MM8AppearanceBodyBinding> bodies;
    MM8AppearanceState state;
    Domain() {
        instances.push_back({"test:inactive", "test:definition", 3, 50});
        for (const auto &row : instances) {
            bodies.push_back({row.instanceId, 4, 8});
            state.characters.push_back({row.instanceId, {4, std::nullopt}, {8, std::nullopt}});
        }
    }
};
} // namespace

UNIT_TEST(MM8AppearanceState, CanonicalOwnedWireKeepsCurrentPreviousAppearanceAndModelVersionsDistinct) {
    auto state = wireLooks();
    Blob encoded;
    encodeMM8AppearanceState(state, GameTitle::MM8, &encoded);
    std::ranges::reverse(state.characters);
    Blob reordered;
    encodeMM8AppearanceState(state, GameTitle::MM8, &reordered);
    EXPECT_EQ(encoded.str(), reordered.str());
    EXPECT_EQ(encoded.str().substr(0, 4), "EC8A");
    MM8AppearanceState decoded;
    decodeMM8AppearanceState(encoded, GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded.characters[1].current.selection->appearance.version, UINT32_MAX);
    EXPECT_EQ(decoded.characters[1].current.selection->model.version, 7u);
    EXPECT_EQ(decoded.characters[0].previous.selection->appearance.id, "test:previous");
    EXPECT_FALSE(decoded.characters[0].current.selection);
    encoded = Blob();
    state.characters.clear();
    EXPECT_EQ(decoded, wireLooks());
}

UNIT_TEST(MM8AppearanceState, EveryTruncationMalformedHeaderAndSlotRefusesWithoutReplacingOutput) {
    Blob encoded;
    encodeMM8AppearanceState(wireLooks(), GameTitle::MM8, &encoded);
    const std::string baseline(encoded.str());
    MM8AppearanceState output = wireLooks();
    for (size_t n = 0; n < baseline.size(); ++n) {
        EXPECT_THROW(decodeMM8AppearanceState(Blob::view(baseline.substr(0, n)), GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output, wireLooks());
    }
    std::vector<std::string> bad = {baseline + "trailing", std::string(1024 * 1024 + 1, '\0')};
    for (const auto &[offset, value] : std::array<std::pair<size_t, uint32_t>, 17>{{
        {0, 0}, {4, 0}, {8, 7}, {12, 1}, {16, 0}, {16, UINT32_MAX}, {20, 129}, {22, 1},
        {24, 30}, {28, 2}, {32, 7}, {36, 1}, {40, 1}, {44, 30}, {48, 0}, {52, 0}, {56, 0}
    }}) {
        bad.push_back(baseline);
        patch(&bad.back(), offset, value, offset == 20 || offset == 22 || offset == 40 ? 2 : 4);
    }
    for (const auto &bytes : bad) {
        EXPECT_THROW(decodeMM8AppearanceState(Blob::view(bytes), GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output, wireLooks());
    }
    auto future = baseline;
    patch(&future, 4, 2);
    EXPECT_THROW(decodeMM8AppearanceState(Blob::view(future), GameTitle::MM8, &output), mm8::SessionCompatibilityError);
    EXPECT_THROW(decodeMM8AppearanceState(encoded, GameTitle::MM7, &output), Exception);
    EXPECT_EQ(output, wireLooks());
}

UNIT_TEST(MM8AppearanceState, DuplicateWireInstancesAndReservedProviderIdsAreNeverNativeAliases) {
    MM8AppearanceState state = {{{"test:a", {0, std::nullopt}, {0, std::nullopt}}, {"test:b", {1, std::nullopt}, {1, std::nullopt}}}};
    Blob encoded;
    encodeMM8AppearanceState(state, GameTitle::MM8, &encoded);
    std::string bytes(encoded.str());
    const size_t secondId = 20 + 44 + 6 + 44;
    bytes.replace(secondId, 6, "test:a");
    auto output = wireLooks();
    EXPECT_THROW(decodeMM8AppearanceState(Blob::view(bytes), GameTitle::MM8, &output), Exception);
    EXPECT_EQ(output, wireLooks());
    std::vector<MM8AppearanceState> invalid;
    for (const std::string &id : {"", "bad", "Bad:a", "test:1a", "test:a:b", "test:a/b", "mm8:claimed-provider"}) {
        invalid.push_back(wireLooks());
        invalid.back().characters[1].current.selection->appearance.id = id;
        invalid.push_back(wireLooks());
        invalid.back().characters[1].current.selection->model.id = id;
    }
    for (int face : {-1, 30}) {
        invalid.push_back(wireLooks());
        invalid.back().characters[0].previous.nativeShadow = face;
    }
    invalid.push_back(wireLooks());
    invalid.back().characters[1].current.selection->model.version = 0;
    invalid.push_back(wireLooks());
    invalid.back().characters[1].current.selection->appearance.version = 0;
    invalid.push_back(wireLooks());
    invalid.back().characters[1].instanceId = invalid.back().characters[0].instanceId;
    invalid.push_back({});
    Blob destination = Blob::fromString("unchanged");
    for (const auto &candidate : invalid) {
        EXPECT_THROW(encodeMM8AppearanceState(candidate, GameTitle::MM8, &destination), Exception);
        EXPECT_EQ(destination.str(), "unchanged");
    }
}

UNIT_TEST(MM8AppearanceState, AggregateByteLimitIsCheckedBeforeEncodedOutputPublication) {
    MM8AppearanceState state;
    auto selection = choice("x:" + std::string(126, 'a'));
    selection.model.id = "y:" + std::string(126, 'b');
    for (int i = 0; i < 2000; ++i)
        state.characters.push_back({"z:" + std::string(100, 'c') + std::to_string(i), {4, selection}, {8, selection}});
    Blob output = Blob::fromString("unchanged");
    EXPECT_THROW(encodeMM8AppearanceState(state, GameTitle::MM8, &output), Exception);
    EXPECT_EQ(output.str(), "unchanged");
    EXPECT_THROW(encodeMM8AppearanceState(wireLooks(), GameTitle::MM6, &output), Exception);
    EXPECT_EQ(output.str(), "unchanged");
}

UNIT_TEST(MM8AppearanceState, EveryRetainedBodyAndBothFaceShadowsValidateBeforeProviderLookup) {
    Domain domain;
    const MM8ForkContext context(GameTitle::MM8, domain.instances);
    EXPECT_NO_THROW(validateMM8AppearanceBodyBindings(domain.state, context, domain.bodies));
    std::ranges::reverse(domain.bodies);
    std::ranges::reverse(domain.state.characters);
    EXPECT_NO_THROW(validateMM8AppearanceBodyBindings(domain.state, context, domain.bodies));
    for (bool previous : {false, true}) {
        auto wrong = domain.state;
        auto &slot = previous ? wrong.characters[0].previous : wrong.characters[0].current;
        slot.nativeShadow ^= 1;
        EXPECT_THROW(validateMM8AppearanceBodyBindings(wrong, context, domain.bodies), Exception);
    }
    auto wrong = domain.state;
    wrong.characters.pop_back();
    EXPECT_THROW(validateMM8AppearanceBodyBindings(wrong, context, domain.bodies), Exception);
    auto bodies = domain.bodies;
    bodies[0].instanceId = bodies[1].instanceId;
    EXPECT_THROW(validateMM8AppearanceBodyBindings(domain.state, context, bodies), Exception);
    auto sparse = domain.instances;
    sparse.back().rosterIndex = 51;
    const MM8ForkContext gap(GameTitle::MM8, sparse);
    EXPECT_THROW(validateMM8AppearanceBodyBindings(domain.state, gap, domain.bodies), Exception);
}

UNIT_TEST(MM8AppearanceState, NativeChoicesNeedNoProviderAndPreviousCustomChoiceRequiresItsExactProvider) {
    Domain domain;
    EXPECT_NO_THROW(requireMM8AppearanceResources(domain.state, nullptr));
    domain.state.characters[0].previous.selection = choice();
    EXPECT_THROW(requireMM8AppearanceResources(domain.state, nullptr), mm8::SessionCompatibilityError);
    const mm8::AppearanceCatalog nativeOnly(GameTitle::MM8, {}, {}, {}, {});
    EXPECT_THROW(requireMM8AppearanceResources(domain.state, &nativeOnly), mm8::SessionCompatibilityError);
}

static mm8::AppearanceCatalog appearancesWithSpareModel() {
    // The synthetic pack plus a second model that no appearance uses.
    const auto native = mm8test::appearances();
    const mm8::AppearanceModelRef spare{"test:rig2", 1};
    const auto body = RgbaImage::solid(Color(200, 100, 50), 4, 6);
    const auto portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    const auto bust = RgbaImage::solid(Color(70, 80, 90), 63, 73);
    const auto background = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    const mm8::AppearanceImageLayer layer{{"art:body", std::nullopt}, {2, 3}};
    const std::array models = {native.model(mm8test::appearanceChoice().model),
        mm8::AppearanceModelDefinition{spare, {20, 30}, {{"body", {layer}}}, {}, {}}};
    const std::array contracts = {native.requirements(mm8test::appearanceChoice().model),
        mm8::AppearanceModelRequirements{spare, {"body"}, {}}};
    const std::array definitions = {*native.resolve({4, mm8test::appearanceChoice().appearance})};
    const std::array<mm8::AppearanceAssetInput, 4> assets = {{{"art:portrait", portrait}, {"art:bust", bust},
        {"art:background", background}, {"art:body", body}}};
    return {GameTitle::MM8, definitions, models, contracts, assets};
}

static std::string providerRefusal(const MM8AppearanceState &state, const mm8::AppearanceCatalog *catalog) {
    try {
        requireMM8AppearanceResources(state, catalog);
    } catch (const mm8::SessionCompatibilityError &error) {
        return error.what();
    }
    return {};
}

UNIT_TEST(MM8AppearanceState, EveryUnsupportedProviderCaseRefusesAsCompatibilityWithItsOwnMessage) {
    // Each way the loaded pack can fail a saved look refuses as missing content, so no older backup replaces the save.
    const auto catalog = appearancesWithSpareModel();
    const auto saved = mm8test::appearanceChoice();
    struct Case {
        int face;
        mm8::AppearanceSelection selection;
        bool provider;
        std::string message;
    };
    const std::array<Case, 7> cases = {{
        {4, saved, false, "MM8 save needs appearance 'test:face-a' version 2 for 'test:inactive', and no appearance/model "
            "provider is loaded"},
        {4, {{"test:absent", 2}, saved.model}, true, "MM8 save needs appearance 'test:absent' version 2 for 'test:inactive', "
            "and no loaded appearance pack defines it"},
        {8, saved, true, "MM8 save needs appearance 'test:face-a' version 2 for 'test:inactive' on native face 8, and the "
            "loaded appearance pack defines it on native face 4"},
        {4, {{"test:face-a", 1}, saved.model}, true, "MM8 save needs appearance 'test:face-a' version 1 for 'test:inactive'. "
            "The loaded appearance pack has version 2, which does not accept saves made with version 1"},
        {4, {saved.appearance, {"test:absent-rig", 3}}, true, "MM8 save needs appearance model 'test:absent-rig' version 3 "
            "for 'test:inactive', and no loaded appearance pack defines it"},
        {4, {saved.appearance, {"test:rig", 2}}, true, "MM8 save needs appearance model 'test:rig' version 2 for "
            "'test:inactive'. The loaded appearance pack has version 3, which does not accept saves made with version 2"},
        {4, {saved.appearance, {"test:rig2", 1}}, true, "MM8 save needs appearance 'test:face-a' version 2 for "
            "'test:inactive' with model 'test:rig2' version 1, and the loaded appearance uses model 'test:rig' version 3"},
    }};
    Domain domain;
    domain.state.characters.back().current = {4, saved};
    EXPECT_NO_THROW(requireMM8AppearanceResources(domain.state, &catalog));
    for (bool previous : {false, true}) {
        for (const Case &entry : cases) {
            SCOPED_TRACE(entry.message);
            Domain refused;
            auto &slot = previous ? refused.state.characters.back().previous : refused.state.characters.back().current;
            slot = {entry.face, entry.selection};
            EXPECT_EQ(providerRefusal(refused.state, entry.provider ? &catalog : nullptr), entry.message);
        }
    }
}

UNIT_TEST(MM8AppearanceState, CharacterCopiesOwnBothChoicesAndZeroClearsThem) {
    Character original;
    original.mm8Appearance = choice();
    original.mm8PreviousAppearance = choice("test:previous", 3);
    Character copied(original);
    original.mm8Appearance->model.version = 99;
    Character moved(std::move(copied));
    EXPECT_EQ(moved.mm8Appearance, choice());
    EXPECT_EQ(moved.mm8PreviousAppearance, choice("test:previous", 3));
    moved.Zero();
    EXPECT_FALSE(moved.mm8Appearance);
    EXPECT_FALSE(moved.mm8PreviousAppearance);
}
