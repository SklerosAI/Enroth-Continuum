#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static_assert(!std::is_default_constructible_v<MM8PartyRecord>);

static std::string arbitraryPartyBytes() {
    std::string result(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<char>((i * 13 + 41) % 256);
    return result;
}

static std::string partyBytes(const MM8PartyRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static std::string characterBytes(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static void setFixtureDword(std::string *bytes, size_t offset, int32_t value) {
    const uint32_t bits = static_cast<uint32_t>(value);
    for (size_t i = 0; i < 4; ++i)
        (*bytes)[offset + i] = static_cast<char>((bits >> (8 * i)) & 0xFF);
}

UNIT_TEST(MM8PartyRecord, LosslessRawInputDoesNotImplyValidActiveMapping) {
    std::string input = arbitraryPartyBytes();
    const std::string original = input;
    MM8PartyRecord party(Blob::view(input));
    EXPECT_EQ(party.bytes().size(), 598132);
    EXPECT_EQ(partyBytes(party), original);
    EXPECT_THROW(party.activeRosterIndexes(), Exception);
    EXPECT_EQ(partyBytes(party), original);
    input[0] = 'x'; // The constructor must not retain a mutable caller-owned view as its authoritative backing.
    EXPECT_EQ(partyBytes(party), original);
    for (size_t length : {0u, 1u, 598131u, 598133u}) {
        SCOPED_TRACE(length);
        const Blob invalid = Blob::fromString(std::string(length, '\0'));
        EXPECT_THROW(MM8PartyRecord{invalid}, Exception);
        EXPECT_THROW(deserialize(invalid, &party), Exception);
        EXPECT_EQ(partyBytes(party), original);
    }
}

UNIT_TEST(MM8PartyRecord, AllFiftyCharactersAreDetachedSlicesWithIsolatedReplacement) {
    const std::string original = arbitraryPartyBytes();
    MM8PartyRecord party(Blob::fromString(original));
    for (int index = 0; index < 50; ++index) {
        SCOPED_TRACE(index);
        const size_t offset = 2540 + index * 7464;
        MM8CharacterRecord character = party.character(index);
        EXPECT_EQ(characterBytes(character), original.substr(offset, 7464));
        character.setClassType(*mm8::engineClass(index % 16));
        EXPECT_EQ(partyBytes(party), original); // A returned character never aliases the party's bytes.
        MM8PartyRecord changed = party;
        changed.replaceCharacter(index, character);
        std::string expected = original;
        expected[offset + 0x352] = index % 16;
        EXPECT_EQ(partyBytes(changed), expected);
        EXPECT_EQ(partyBytes(party), original);
    }
    for (int index : {-1, 50, 99}) {
        SCOPED_TRACE(index);
        EXPECT_THROW(party.character(index), Exception);
        EXPECT_THROW(party.replaceCharacter(index, MM8CharacterRecord{}), Exception);
        EXPECT_EQ(partyBytes(party), original);
    }
    for (size_t length : {0u, 7463u, 7465u}) {
        EXPECT_THROW(party.replaceCharacter(49, Blob::fromString(std::string(length, '\0'))), Exception);
        EXPECT_EQ(partyBytes(party), original);
    }
}

UNIT_TEST(MM8PartyRecord, ValidMappingReplacesOnlyTheIndexAndCountBytesWithCopyOnWrite) {
    const std::string original = arbitraryPartyBytes();
    MM8PartyRecord originalParty(Blob::fromString(original));
    MM8PartyRecord party = originalParty;
    for (const std::vector<int> &indexes : {std::vector<int>{}, {49}, {0, 49, 7}, {0, 49, 7, 12, 28}}) {
        SCOPED_TRACE(indexes.size());
        party.setActiveRosterIndexes(indexes);
        EXPECT_EQ(party.activeRosterIndexes(), indexes);
        EXPECT_EQ(party.rawActiveCount(), indexes.size());
        std::string expected = original;
        std::array<int32_t, 5> raw;
        raw.fill(-1);
        for (size_t i = 0; i < indexes.size(); ++i)
            raw[i] = indexes[i];
        for (size_t i = 0; i < raw.size(); ++i)
            setFixtureDword(&expected, 375740 + 4 * i, raw[i]);
        setFixtureDword(&expected, 375760, indexes.size());
        EXPECT_EQ(party.rawActiveRosterIndexes(), raw);
        EXPECT_EQ(partyBytes(party), expected);
        EXPECT_EQ(partyBytes(originalParty), original);
    }
    const std::string prior = partyBytes(party);
    for (const std::vector<int> &invalid : {std::vector<int>{0, 49, 49}, {-1}, {50}, {0, 1, 2, 3, 4, 5}}) {
        EXPECT_THROW(party.setActiveRosterIndexes(invalid), Exception);
        EXPECT_EQ(partyBytes(party), prior);
    }
}

UNIT_TEST(MM8PartyRecord, MalformedRawMappingsRemainInspectableWithoutNormalization) {
    std::string valid = arbitraryPartyBytes();
    for (int i = 0; i < 5; ++i)
        setFixtureDword(&valid, 375740 + 4 * i, i == 0 ? 49 : -1);
    setFixtureDword(&valid, 375760, 1);
    using Mutation = std::function<void(std::string *)>;
    const std::array<Mutation, 8> mutations = {
        [](auto *v) { setFixtureDword(v, 375760, -1); },
        [](auto *v) { setFixtureDword(v, 375760, 6); },
        [](auto *v) { setFixtureDword(v, 375760, 0); }, // Occupied entry beyond count.
        [](auto *v) { setFixtureDword(v, 375740, -1); }, // Gap within count.
        [](auto *v) { setFixtureDword(v, 375740, 50); },
        [](auto *v) { setFixtureDword(v, 375740, -2); },
        [](auto *v) { setFixtureDword(v, 375760, 2); setFixtureDword(v, 375744, 49); }, // Duplicate.
        [](auto *v) { setFixtureDword(v, 375748, 7); }, // Noncompact occupied tail.
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        std::string invalid = valid;
        mutations[i](&invalid);
        MM8PartyRecord party(Blob::fromString(invalid));
        EXPECT_THROW(party.activeRosterIndexes(), Exception);
        EXPECT_EQ(partyBytes(party), invalid);
        // Raw count/index access itself does not throw, infer a default four, or compact an imported record.
        EXPECT_NO_THROW(party.rawActiveCount());
        EXPECT_NO_THROW(party.rawActiveRosterIndexes());
        EXPECT_EQ(partyBytes(party), invalid);
    }
    setFixtureDword(&valid, 375740, INT32_MIN);
    setFixtureDword(&valid, 375744, INT32_MAX);
    setFixtureDword(&valid, 375760, INT32_MIN);
    MM8PartyRecord signedExtremes(Blob::fromString(valid));
    EXPECT_EQ(signedExtremes.rawActiveCount(), INT32_MIN);
    EXPECT_EQ(signedExtremes.rawActiveRosterIndexes()[0], INT32_MIN);
    EXPECT_EQ(signedExtremes.rawActiveRosterIndexes()[1], INT32_MAX);
}
