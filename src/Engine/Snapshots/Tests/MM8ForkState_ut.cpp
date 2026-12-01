#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8ForkState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8ForkState sampleForkState() {
    MM8ForkState state;
    state.architectRingClaimed = true;
    state.warlordRingClaimed = true;
    state.characters = {{"example:alice-instance", "example:cleric", 3, true},
                        {"example:bob-instance", "example:cleric", 3, false}};
    return state;
}

UNIT_TEST(MM8ForkState, VariableIdentityRecordsHaveCanonicalOrderAndDistinctInstances) {
    auto state = sampleForkState();
    Blob first;
    encodeMM8ForkState(state, GameTitle::MM8, &first);
    std::ranges::reverse(state.characters);
    Blob second;
    encodeMM8ForkState(state, GameTitle::MM8, &second);
    EXPECT_EQ(first.str(), second.str());
    MM8ForkState restored;
    decodeMM8ForkState(first, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, sampleForkState());
    for (int index = 0; index < 60; ++index)
        state.characters.push_back({"other:instance-" + std::to_string(index), "other:template", 1, index % 2 != 0});
    encodeMM8ForkState(state, GameTitle::MM8, &second);
    decodeMM8ForkState(second, GameTitle::MM8, &restored);
    EXPECT_EQ(restored.characters.size(), 62);
    EXPECT_THROW(encodeMM8ForkState(state, GameTitle::MM7, &second), Exception);
    EXPECT_THROW(decodeMM8ForkState(first, GameTitle::MM6, &restored), Exception);
}

UNIT_TEST(MM8ForkState, MalformedWireAndUnsupportedFlagsRefuseWithoutReplacingOutput) {
    Blob encoded;
    encodeMM8ForkState(sampleForkState(), GameTitle::MM8, &encoded);
    const std::string baseline(encoded.str());
    std::vector<std::string> invalid;
    for (size_t length : {size_t(0), size_t(19), baseline.size() - 1})
        invalid.push_back(baseline.substr(0, length));
    for (const auto [offset, value] : std::array<std::pair<size_t, char>, 7>{{{0, 'X'}, {4, 2}, {8, 7}, {12, 8}, {16, 127}, {20, 129}, {28, 2}}}) {
        invalid.push_back(baseline);
        invalid.back()[offset] = value;
    }
    invalid.push_back(baseline + "trailing");
    auto output = sampleForkState();
    for (const auto &bytes : invalid) {
        EXPECT_THROW(decodeMM8ForkState(Blob::view(bytes), GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output, sampleForkState());
    }
    auto invalidState = sampleForkState();
    invalidState.characters.back().instanceId = invalidState.characters.front().instanceId;
    Blob preserved = Blob::fromString("unchanged");
    EXPECT_THROW(encodeMM8ForkState(invalidState, GameTitle::MM8, &preserved), Exception);
    EXPECT_EQ(preserved.str(), "unchanged");
    invalidState = sampleForkState();
    invalidState.characters.back().definitionVersion = 0;
    EXPECT_THROW(encodeMM8ForkState(invalidState, GameTitle::MM8, &preserved), Exception);
    invalidState.characters.back().definitionVersion = 1;
    invalidState.characters.back().instanceId = "Bad:identity";
    EXPECT_THROW(encodeMM8ForkState(invalidState, GameTitle::MM8, &preserved), Exception);
    EXPECT_EQ(preserved.str(), "unchanged");
}

UNIT_TEST(MM8ForkState, CustomDefinitionsDoNotBindOrRenumberNativeInstances) {
    mm8::RecruitCatalog catalog;
    const auto before = makeMM8NativeForkContext(catalog);
    catalog.registerCustom(std::array<mm8::RecruitIdentity, 2>{{{"example:alice", 2, {}, {}}, {"example:bob", 1, {}, {}}}});
    const auto after = makeMM8NativeForkContext(catalog);
    Blob first;
    Blob second;
    encodeMM8ForkState(makeMM8NeutralForkState(before), GameTitle::MM8, &first);
    encodeMM8ForkState(makeMM8NeutralForkState(after), GameTitle::MM8, &second);
    EXPECT_EQ(first.str(), second.str());
    EXPECT_EQ(after.bindings().size(), 50);
    auto bindings = before.bindings();
    bindings.push_back({"example:alice-copy-a", "example:alice", 2, 50});
    bindings.push_back({"example:alice-copy-b", "example:alice", 2, 51});
    const MM8ForkContext extended(GameTitle::MM8, bindings);
    const auto state = makeMM8NeutralForkState(extended);
    EXPECT_NO_THROW(validateMM8ForkBindings(state, extended, 52));
    EXPECT_THROW(validateMM8ForkBindings(state, extended, 50), Exception);
    auto incompatible = state;
    incompatible.characters.back().definitionVersion++;
    EXPECT_THROW(validateMM8ForkBindings(incompatible, extended, 52), Exception);
    bindings.back().rosterIndex = 49;
    EXPECT_THROW(MM8ForkContext(GameTitle::MM8, bindings), Exception);
    bindings = before.bindings();
    bindings[0].definitionId = "example:replacement";
    EXPECT_THROW(MM8ForkContext(GameTitle::MM8, bindings), Exception);
    EXPECT_THROW(MM8ForkContext(GameTitle::MM7, before.bindings()), Exception);
}

UNIT_TEST(MM8ForkState, ClaimsAndInactiveTraitsFollowIdentityAcrossActiveOrderAndApplyAtomically) {
    const auto context = makeMM8NativeForkContext();
    auto source = std::make_unique<Party>();
    source->pCharacters.configureForTitle(GameTitle::MM8);
    source->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 49});
    source->architectRingClaimed = true;
    source->warlordRingClaimed = true;
    source->magisterRingClaimed = true;
    source->pCharacters.rosterAt(49).architectAlchemyTraining = true;
    const auto state = captureMM8ForkState(*source, context);
    auto target = std::make_unique<Party>();
    target->pCharacters.configureForTitle(GameTitle::MM8);
    target->pCharacters.setActiveRosterIds(std::array<size_t, 2>{49, 0});
    EXPECT_NO_THROW(applyMM8ForkState(state, context, target.get()));
    EXPECT_TRUE(target->pCharacters[0].architectAlchemyTraining);
    EXPECT_FALSE(target->pCharacters[1].architectAlchemyTraining);
    EXPECT_EQ(captureMM8ForkState(*target, context), state);
    auto invalid = state;
    invalid.characters.back().definitionId = "missing:definition";
    EXPECT_THROW(applyMM8ForkState(invalid, context, target.get()), Exception);
    EXPECT_EQ(captureMM8ForkState(*target, context), state);
    invalid = state;
    invalid.characters.pop_back();
    EXPECT_THROW(applyMM8ForkState(invalid, context, target.get()), Exception);
    EXPECT_EQ(captureMM8ForkState(*target, context), state);
    invalid = state;
    invalid.characters.back().instanceId = "example:unknown";
    EXPECT_THROW(applyMM8ForkState(invalid, context, target.get()), Exception);
    EXPECT_EQ(captureMM8ForkState(*target, context), state);
}
