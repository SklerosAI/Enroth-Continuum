#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr std::array<PartyBuff, 20> keys = {
    PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_BODY, PARTY_BUFF_DAY_OF_GODS, PARTY_BUFF_DETECT_LIFE,
    PARTY_BUFF_RESIST_EARTH, PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_FLY,
    PARTY_BUFF_HASTE, PARTY_BUFF_HEROISM, PARTY_BUFF_IMMOLATION, PARTY_BUFF_INVISIBILITY,
    PARTY_BUFF_RESIST_MIND, PARTY_BUFF_PROTECTION_FROM_MAGIC, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN,
    PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_WATER_WALK, PARTY_BUFF_WIZARD_EYE,
};

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8PartyRecord patternedRecord(unsigned int seed = 3) {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 255);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static MM8PartyBuffs fields() {
    MM8PartyBuffs result;
    for (size_t i = 0; i < result.buffs.size(); ++i) {
        auto &buff = result.buffs[i];
        buff.expireTimeTicks = INT64_MAX - i;
        buff.power = UINT16_MAX - i;
        buff.mastery = i % 5;
        buff.overlayId = UINT16_MAX - i;
        buff.caster = i % 3 ? 50 : 0;
        buff.flags = i % 2;
    }
    return result;
}

static MM8PartyRecord fixture() {
    MM8PartyRecord record = patternedRecord();
    replaceMM8PartyBuffs(fields(), &record);
    return record;
}

static std::unique_ptr<Party> detachedParty() {
    auto result = std::make_unique<Party>();
    result->pCharacters.configureForTitle(GameTitle::MM8); // Solo native0: caster49 is deliberately inactive.
    return result;
}

static MM8PartyRecord capture(const Party &party, const MM8PartyRecord &original) {
    MM8PartyRecord result = original;
    captureMM8PartyBuffs(party, original, &result);
    return result;
}

UNIT_TEST(MM8PartyBuffs, ArbitraryNativeBitsRoundTripWithoutNormalizingMetadata) {
    for (unsigned int seed = 0; seed < 4; ++seed) {
        MM8PartyRecord record = patternedRecord(seed);
        const MM8PartyRecord retained = record;
        const std::string original = bytesOf(record);
        replaceMM8PartyBuffs(readMM8PartyBuffs(record), &record);
        EXPECT_EQ(bytesOf(record), original);
        EXPECT_EQ(bytesOf(retained), original);
    }
    MM8PartyRecord record = patternedRecord();
    auto raw = fields();
    raw.buffs[0] = {INT64_MIN, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT8_MAX, UINT8_MAX};
    raw.buffs[19] = {INT64_MAX, 0, 0, 0, 0, 0};
    replaceMM8PartyBuffs(raw, &record);
    EXPECT_EQ(readMM8PartyBuffs(record), raw);
}

UNIT_TEST(MM8PartyBuffs, IndependentLittleEndianLayoutChangesOnlyThe320OwnedBytes) {
    MM8PartyRecord record = patternedRecord(11);
    std::string expected = bytesOf(record);
    const auto raw = fields();
    auto integer = [&expected](size_t offset, size_t width, uint64_t value) {
        for (size_t byte = 0; byte < width; ++byte)
            expected[offset + byte] = static_cast<char>((value >> (8 * byte)) & 255);
    };
    for (size_t i = 0; i < 20; ++i) {
        const auto &buff = raw.buffs[i];
        integer(0x8A8 + 16 * i, 8, buff.expireTimeTicks);
        integer(0x8B0 + 16 * i, 2, buff.power);
        integer(0x8B2 + 16 * i, 2, buff.mastery);
        integer(0x8B4 + 16 * i, 2, buff.overlayId);
        integer(0x8B6 + 16 * i, 1, buff.caster);
        integer(0x8B7 + 16 * i, 1, buff.flags);
    }
    replaceMM8PartyBuffs(raw, &record);
    EXPECT_EQ(bytesOf(record), expected);
}

UNIT_TEST(MM8PartyBuffs, WidenedWordAndByteRefusalsLeaveOriginalBackingUnchanged) {
    using Mutation = std::function<void(MM8PartyBuff *)>;
    const std::vector<Mutation> mutations = {
        [](auto *b) { b->power = UINT16_MAX + 1ULL; },
        [](auto *b) { b->mastery = UINT16_MAX + 1ULL; },
        [](auto *b) { b->overlayId = UINT16_MAX + 1ULL; },
        [](auto *b) { b->caster = UINT8_MAX + 1ULL; },
        [](auto *b) { b->flags = UINT8_MAX + 1ULL; },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        MM8PartyRecord record = patternedRecord();
        const std::string before = bytesOf(record);
        auto raw = fields();
        mutations[i](&raw.buffs[19]);
        EXPECT_THROW(replaceMM8PartyBuffs(raw, &record), Exception);
        EXPECT_EQ(bytesOf(record), before);
    }
}

UNIT_TEST(MM8PartyBuffs, AllTwentyKeysPreserveFullWordsOverlaysAndInactiveStableCasterAcrossReordering) {
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    party->pCharacters.rosterAt(49).name = "inactive caster";
    party->pPartyBuffs[PARTY_BUFF_FLY].overlayId = 50000; // Replacing a handle must not release live overlays.
    applyMM8PartyBuffs(original, party.get());
    const auto raw = fields();
    ASSERT_FALSE(party->pCharacters.activeIndexForRoster(49));
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto &buff = party->pPartyBuffs[keys[i]];
        EXPECT_EQ(buff.expireTime.ticks(), raw.buffs[i].expireTimeTicks);
        EXPECT_EQ(buff.power, raw.buffs[i].power);
        EXPECT_EQ(std::to_underlying(buff.skillMastery), raw.buffs[i].mastery);
        EXPECT_EQ(buff.overlayId, raw.buffs[i].overlayId);
        EXPECT_EQ(buff.caster, static_cast<int>(raw.buffs[i].caster) - 1);
        EXPECT_EQ(buff.isGM, raw.buffs[i].flags != 0);
    }
    EXPECT_EQ(bytesOf(capture(*party, original)), bytesOf(original));
    const std::array<size_t, 3> members = {7, 49, 0};
    party->pCharacters.setActiveRosterIds(members);
    MM8PartyRecord alias = original;
    captureMM8PartyBuffs(*party, alias, &alias);
    EXPECT_EQ(bytesOf(alias), bytesOf(original));
    EXPECT_EQ(party->pCharacters.rosterAt(49).name, "inactive caster");
    // Producer-specific metadata is preserved as bits rather than reinterpreted as uniform strength/GM fields.
    auto metadata = fields();
    for (size_t slot : {3, 5, 19})
        metadata.buffs[slot].power = 50;
    for (size_t slot : {7, 10, 18}) {
        metadata.buffs[slot].caster = 50;
        metadata.buffs[slot].overlayId = 0;
    }
    MM8PartyRecord modified = original;
    replaceMM8PartyBuffs(metadata, &modified);
    applyMM8PartyBuffs(modified, party.get());
    EXPECT_EQ(bytesOf(capture(*party, modified)), bytesOf(modified));
}

UNIT_TEST(MM8PartyBuffs, LateApplyUnsupportedMetadataNeverPublishesEarlierBuffsOrOtherPartyState) {
    using Mutation = std::function<void(MM8PartyBuff *)>;
    const std::vector<Mutation> mutations = {
        [](auto *b) { b->expireTimeTicks = -1; },
        [](auto *b) { b->expireTimeTicks = INT64_MIN; },
        [](auto *b) { b->mastery = 5; },
        [](auto *b) { b->caster = 51; },
        [](auto *b) { b->flags = 2; },
    };
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    applyMM8PartyBuffs(original, party.get());
    party->uNumGold = 123;
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto raw = fields();
        raw.buffs[0].power = 123;
        mutations[i](&raw.buffs[19]);
        MM8PartyRecord invalid = original;
        replaceMM8PartyBuffs(raw, &invalid);
        EXPECT_THROW(applyMM8PartyBuffs(invalid, party.get()), Exception);
        EXPECT_EQ(bytesOf(capture(*party, original)), bytesOf(original));
        EXPECT_EQ(party->uNumGold, 123);
    }
}

UNIT_TEST(MM8PartyBuffs, ExpiryRetainsSourceAndFlagWhileResetEncodesExternalNativeZero) {
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    applyMM8PartyBuffs(original, party.get());
    auto &expired = party->pPartyBuffs[PARTY_BUFF_WATER_WALK];
    expired.expireTime = Time::fromTicks(-1);
    expired.power = 0;
    expired.skillMastery = MASTERY_NONE;
    expired.overlayId = 0;
    expired.caster = 49;
    expired.isGM = true;
    // Direct reset-shaped assignment avoids invoking any live overlay release helper.
    party->pPartyBuffs[PARTY_BUFF_FLY] = SpellBuff();
    auto expected = fields();
    expected.buffs[18] = {0, 0, 0, 0, 50, 1};
    expected.buffs[7] = {};
    MM8PartyRecord expectedRecord = original;
    replaceMM8PartyBuffs(expected, &expectedRecord);
    const auto encoded = capture(*party, original);
    EXPECT_EQ(bytesOf(encoded), bytesOf(expectedRecord));
    EXPECT_EQ(expired.expireTime.ticks(), -1); // Serialization does not mutate the runtime lifecycle sentinel.
    applyMM8PartyBuffs(encoded, party.get());
    EXPECT_EQ(party->pPartyBuffs[PARTY_BUFF_WATER_WALK].caster, 49);
    EXPECT_TRUE(party->pPartyBuffs[PARTY_BUFF_WATER_WALK].isGM);
    EXPECT_EQ(party->pPartyBuffs[PARTY_BUFF_FLY].caster, -1);
}

UNIT_TEST(MM8PartyBuffs, LateCaptureCustomCasterAndNoncanonicalExpiryRefuseAtomicallyIncludingAliasing) {
    using Mutation = std::function<void(SpellBuff *)>;
    const std::vector<Mutation> mutations = {
        [](auto *b) { b->caster = 50; },
        [](auto *b) { b->caster = -2; },
        [](auto *b) { b->skillMastery = static_cast<Mastery>(-1); },
        [](auto *b) { b->skillMastery = static_cast<Mastery>(5); },
        [](auto *b) { b->expireTime = Time::fromTicks(-2); },
        [](auto *b) { b->expireTime = Time::fromTicks(-1); }, // Still has active payload/overlay metadata.
        [](auto *b) {
            *b = SpellBuff();
            b->expireTime = Time::fromTicks(-1);
            b->power = 1;
        },
        [](auto *b) {
            *b = SpellBuff();
            b->expireTime = Time::fromTicks(-1);
            b->skillMastery = MASTERY_NOVICE;
        },
        [](auto *b) {
            *b = SpellBuff();
            b->expireTime = Time::fromTicks(-1);
            b->overlayId = UINT16_MAX;
        },
    };
    const MM8PartyRecord original = fixture();
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto party = detachedParty();
        applyMM8PartyBuffs(original, party.get());
        party->pPartyBuffs[PARTY_BUFF_RESIST_AIR].power = 123;
        mutations[i](&party->pPartyBuffs[PARTY_BUFF_WIZARD_EYE]);
        MM8PartyRecord destination = patternedRecord(8);
        const std::string before = bytesOf(destination);
        EXPECT_THROW(captureMM8PartyBuffs(*party, original, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), before);
        MM8PartyRecord alias = original;
        EXPECT_THROW(captureMM8PartyBuffs(*party, alias, &alias), Exception);
        EXPECT_EQ(bytesOf(alias), bytesOf(original));
        EXPECT_EQ(party->pPartyBuffs[PARTY_BUFF_RESIST_AIR].power, 123);
    }
}

UNIT_TEST(MM8PartyBuffs, WrongTitleCannotApplyOrCaptureNativePartyBuffs) {
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    party->pCharacters.configureForTitle(GameTitle::MM7);
    party->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power = 123;
    EXPECT_THROW(applyMM8PartyBuffs(original, party.get()), Exception);
    EXPECT_EQ(party->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power, 123);
    MM8PartyRecord destination = original;
    EXPECT_THROW(captureMM8PartyBuffs(*party, original, &destination), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
}
