#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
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

static mm8::FortuneState sampleFortuneState() {
    mm8::FortuneState state;
    mm8::FortuneChest chest;
    chest.mapName = "out01.odm";
    chest.chest = 3;
    chest.fixedSlots = {4, 9};
    MM8ItemRecord marker;
    marker.setRawDword(MM8ItemDword::NUMBER, uint32_t(-3));
    marker.setRawByte(MM8ItemByte::PADDING, 0xA5);
    chest.markers.push_back({2, marker});
    state.chests.emplace("out01.odm:chest:3", chest);
    mm8::FortuneOffer offer;
    offer.kind = mm8::FortuneSource::Bookshelf;
    offer.mapName = "d01.blv";
    offer.event = 31;
    offer.instruction = 5;
    offer.currentOffer.setRawDword(MM8ItemDword::NUMBER, 601);
    offer.bookshelfChoices = {0, 601, 601, 602};
    offer.treasureLevel = 3;
    offer.recipientInstance = "mm8:protagonist";
    state.offers.emplace("d01.blv:shelf:31:5", offer);
    return state;
}

UNIT_TEST(MM8FortuneState, ReceiptsRoundTripNativeMarkerBytesAndPendingOrConsumedOffers) {
    auto state = sampleFortuneState();
    mm8::FortuneState restored;
    const auto pending = mm8::encodeFortuneState(state);
    mm8::decodeFortuneState(pending, &restored);
    EXPECT_EQ(restored, state);
    state.offers.begin()->second.consumed = true;
    mm8::decodeFortuneState(mm8::encodeFortuneState(state), &restored);
    EXPECT_EQ(restored, state);
    EXPECT_NE(mm8::encodeFortuneState(restored).str(), pending.str());
}

UNIT_TEST(MM8FortuneState, MalformedOrDuplicateProvenanceRefusesWithoutReplacingState) {
    const auto baseline = sampleFortuneState();
    const auto bytes = mm8::encodeFortuneState(baseline);
    auto output = baseline;
    for (size_t length = 0; length < bytes.size(); ++length) {
        EXPECT_THROW(mm8::decodeFortuneState(Blob::view(bytes.str().substr(0, length)), &output), Exception);
        ASSERT_EQ(output, baseline);
    }
    EXPECT_THROW(mm8::decodeFortuneState(Blob::fromString(std::string(bytes.str()) + "extra"), &output), Exception);
    auto invalid = baseline;
    invalid.chests.begin()->second.fixedSlots.push_back(2); // A random marker cannot also own a fixed slot.
    EXPECT_THROW(mm8::encodeFortuneState(invalid), Exception);
    invalid = baseline;
    invalid.offers.begin()->second.bookshelfChoices.push_back(803);
    EXPECT_THROW(mm8::encodeFortuneState(invalid), Exception);
    invalid = baseline;
    invalid.chests.begin()->second.chest = 4;
    EXPECT_THROW(mm8::encodeFortuneState(invalid), Exception);
    EXPECT_EQ(output, baseline);
}

UNIT_TEST(MM8FortuneState, AChestThatIdentifiesItsLootNeedsVersionTwoAndVersionOneReceiptsStillLoad) {
    // A chest receipt records whether the shipped chest identifies its loot. Receipts written before that decode as
    // chests that don't, and a version 2 packet must carry at least one chest that does.
    auto state = sampleFortuneState();
    const auto legacy = mm8::encodeFortuneState(state);
    ASSERT_EQ(legacy.str()[4], 1);
    state.chests.begin()->second.identifiesLoot = true;
    const auto extended = mm8::encodeFortuneState(state);
    ASSERT_EQ(extended.str()[4], 2);
    EXPECT_EQ(extended.size(), legacy.size() + 4);
    mm8::FortuneState restored;
    mm8::decodeFortuneState(extended, &restored);
    EXPECT_EQ(restored, state);
    mm8::decodeFortuneState(legacy, &restored);
    EXPECT_FALSE(restored.chests.begin()->second.identifiesLoot);
    restored.chests.begin()->second.identifiesLoot = true;
    EXPECT_EQ(restored, state);

    const auto &[key, chest] = *state.chests.begin();
    const size_t flagOffset = 16 + 4 + key.size() + 4 + chest.mapName.size() + 4; // Header and count, key, map name, chest number.
    ASSERT_EQ(extended.str()[flagOffset], 1);
    const auto baseline = restored;
    for (char flag : {0, 2}) {
        std::string bytes(extended.str());
        bytes[flagOffset] = flag;
        EXPECT_THROW(mm8::decodeFortuneState(Blob::fromString(std::move(bytes)), &restored), Exception);
        EXPECT_EQ(restored, baseline);
    }
}

UNIT_TEST(MM8ForkState, FortuneRequiresVersionTwoWhileExistingNeutralPacketsRemainVersionOne) {
    auto state = sampleForkState();
    Blob legacy;
    encodeMM8ForkState(state, GameTitle::MM8, &legacy);
    ASSERT_EQ(legacy.str()[4], 1);
    state.fortune = sampleFortuneState();
    Blob extended;
    encodeMM8ForkState(state, GameTitle::MM8, &extended);
    EXPECT_EQ(extended.str()[4], 2);
    MM8ForkState restored;
    decodeMM8ForkState(extended, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, state);
    decodeMM8ForkState(legacy, GameTitle::MM8, &restored);
    EXPECT_TRUE(restored.fortune.empty());
    auto missing = std::string(legacy.str());
    missing[4] = 2;
    EXPECT_THROW(decodeMM8ForkState(Blob::view(missing), GameTitle::MM8, &restored), Exception);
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

UNIT_TEST(MM8ForkState, CollectionStorageUsesRequiredVersionThreeAndPreservesRawItemBytes) {
    auto source = sampleForkState();
    source.collection.initialized = true;
    source.collection.collected.front() = true;
    source.collection.collected.back() = true;
    MM8ItemRecord item;
    item.setRawDword(MM8ItemDword::NUMBER, 500);
    item.setRawDword(MM8ItemDword::FLAGS, 0xE0000203);
    item.setRawByte(MM8ItemByte::PADDING, 0xA7);
    item.setRawByte(MM8ItemByte::OWNER, 0xF1);
    item.setExpirationBits(UINT64_MAX - 5);
    source.storage = {item, item}; // Lossless ownership codec does not invent a native item deduplication policy.
    Blob encoded;
    encodeMM8ForkState(source, GameTitle::MM8, &encoded);
    EXPECT_EQ(encoded.str()[4], 3);
    MM8ForkState restored;
    decodeMM8ForkState(encoded, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, source);
    source.fortune = sampleFortuneState();
    encodeMM8ForkState(source, GameTitle::MM8, &encoded);
    decodeMM8ForkState(encoded, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, source);
}

UNIT_TEST(MM8ForkState, SeerArtifactHistoryUsesVersionFourAndRefusesBitsPastTheArtifactPool) {
    // The Seer's held and sold artifact history round-trips in its own version, with or without collection state.
    auto source = sampleForkState();
    source.recovery.held.front() = true;
    source.recovery.sold.back() = true;
    Blob encoded;
    encodeMM8ForkState(source, GameTitle::MM8, &encoded);
    EXPECT_EQ(encoded.str()[4], 4);
    MM8ForkState restored;
    decodeMM8ForkState(encoded, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, source);
    source.collection.initialized = true;
    source.fortune = sampleFortuneState();
    encodeMM8ForkState(source, GameTitle::MM8, &encoded);
    decodeMM8ForkState(encoded, GameTitle::MM8, &restored);
    EXPECT_EQ(restored, source);

    const auto patched = [&](size_t fromEnd, uint32_t word) {
        std::string bytes(encoded.str());
        for (int i = 0; i < 4; ++i)
            bytes[bytes.size() - fromEnd + i] = static_cast<char>(word >> (8 * i));
        return Blob::fromString(std::move(bytes));
    };
    auto output = source;
    EXPECT_THROW(decodeMM8ForkState(patched(4, 1 << 11), GameTitle::MM8, &output), Exception); // Sold bit 43.
    EXPECT_EQ(output, source);
    std::string cleared(encoded.str());
    std::fill(cleared.end() - 16, cleared.end(), '\0');
    EXPECT_THROW(decodeMM8ForkState(Blob::fromString(std::move(cleared)), GameTitle::MM8, &output), Exception);
    EXPECT_EQ(output, source);
}

UNIT_TEST(MM8ForkState, InvalidCollectionStorageRefusesWithoutReplacingAnyOutputOwner) {
    auto baseline = sampleForkState();
    baseline.collection.initialized = true;
    MM8ItemRecord item;
    item.setRawDword(MM8ItemDword::NUMBER, 1);
    baseline.storage.push_back(item);
    Blob encoded;
    encodeMM8ForkState(baseline, GameTitle::MM8, &encoded);
    auto output = baseline;
    for (size_t size = 0; size < encoded.size(); ++size) {
        EXPECT_THROW(decodeMM8ForkState(Blob::view(encoded.str().substr(0, size)), GameTitle::MM8, &output), Exception);
        ASSERT_EQ(output, baseline);
    }
    auto invalid = baseline;
    invalid.collection.initialized = false;
    invalid.collection.collected[0] = true;
    EXPECT_THROW(encodeMM8ForkState(invalid, GameTitle::MM8, &encoded), Exception);
    invalid = baseline;
    invalid.storage[0].setRawDword(MM8ItemDword::NUMBER, uint32_t(-1));
    EXPECT_THROW(encodeMM8ForkState(invalid, GameTitle::MM8, &encoded), Exception);
    invalid = baseline;
    invalid.storage.resize(4097, item);
    EXPECT_THROW(encodeMM8ForkState(invalid, GameTitle::MM8, &encoded), Exception);
    EXPECT_EQ(output, baseline);
}
