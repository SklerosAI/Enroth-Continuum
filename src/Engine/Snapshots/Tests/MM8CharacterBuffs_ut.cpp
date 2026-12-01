#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string buffRecordBytes(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static MM8CharacterRecord opaqueBuffRecord() {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + (i >> 8) + 31) & 0xFF);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

static MM8CharacterBuffs supportedBuffs() {
    MM8CharacterBuffs result;
    for (size_t i = 0; i < result.buffs.size(); ++i) {
        result.buffs[i].expireTimeTicks = (int64_t{1} << 32) + i * 117;
        result.buffs[i].power = 1100 + i * 31;
        result.buffs[i].mastery = i % 5;
    }
    result.buffs[0].expireTimeTicks = 0;
    result.buffs[6].overlayId = 65535; // Hammerhands carries its full native level metadata word.
    result.buffs[26].expireTimeTicks = std::numeric_limits<int64_t>::max();
    result.buffs[26].power = 65535;
    return result;
}

using BuffSignature = std::tuple<int64_t, uint16_t, int, uint16_t, int, bool>;

static std::vector<BuffSignature> buffSignatures(const Character &character) {
    std::vector<BuffSignature> result;
    auto append = [&result](const SpellBuff &buff) {
        result.emplace_back(buff.expireTime.ticks(), buff.power, std::to_underlying(buff.skillMastery),
                            buff.overlayId, buff.caster, buff.isGM);
    };
    for (const SpellBuff &buff : character.pCharacterBuffs)
        append(buff);
    for (const SpellBuff &buff : character.mm8CharacterBuffs)
        append(buff);
    return result;
}

UNIT_TEST(MM8CharacterBuffs, ArbitraryRawBuffBitsRoundTripWithoutRuntimeInterpretation) {
    const MM8CharacterRecord original = opaqueBuffRecord();
    const std::string bytes = buffRecordBytes(original);
    const MM8CharacterBuffs fields = readMM8CharacterBuffs(original);
    MM8CharacterRecord restored = original;
    replaceMM8CharacterBuffs(fields, &restored);
    EXPECT_EQ(buffRecordBytes(restored), bytes);
    const MM8CharacterBuff first = fields.buffs[0];
    const auto byte = [&](size_t offset) { return static_cast<unsigned char>(bytes[offset]); };
    EXPECT_EQ(first.power, byte(0x1A3C) + 256 * byte(0x1A3D));
    EXPECT_EQ(first.mastery, byte(0x1A3E) + 256 * byte(0x1A3F));
    EXPECT_EQ(first.overlayId, byte(0x1A40) + 256 * byte(0x1A41));
    EXPECT_EQ(first.caster, byte(0x1A42));
    EXPECT_EQ(first.flags, byte(0x1A43));
    EXPECT_EQ(fields.buffs[26].caster, byte(0x1BE2));
    EXPECT_EQ(fields.buffs[26].flags, byte(0x1BE3));
}

UNIT_TEST(MM8CharacterBuffs, RawReplacementTouchesOnlyItsExactLastSixteenBytes) {
    MM8CharacterRecord record = opaqueBuffRecord();
    auto fields = readMM8CharacterBuffs(record);
    fields.buffs[26] = {std::numeric_limits<int64_t>::min(), 0xFFFF, 0xFEDC, 0xABCD, 0xE1, 0xF2};
    std::string expected = buffRecordBytes(record);
    const std::array<unsigned char, 16> lastBytes = {
        0, 0, 0, 0, 0, 0, 0, 0x80, 0xFF, 0xFF, 0xDC, 0xFE, 0xCD, 0xAB, 0xE1, 0xF2,
    };
    for (size_t i = 0; i < lastBytes.size(); ++i)
        expected[0x1BD4 + i] = static_cast<char>(lastBytes[i]);
    replaceMM8CharacterBuffs(fields, &record);
    EXPECT_EQ(buffRecordBytes(record), expected);
    EXPECT_EQ(readMM8CharacterBuffs(record), fields);
    fields.buffs[0].expireTimeTicks = -1;
    replaceMM8CharacterBuffs(fields, &record);
    EXPECT_EQ(readMM8CharacterBuffs(record).buffs[0].expireTimeTicks, -1);
}

UNIT_TEST(MM8CharacterBuffs, AllTwentySevenExplicitKeysPreserveUniquePayloadsAndUnsignedPower) {
    const MM8CharacterBuffs fields = supportedBuffs();
    constexpr std::array<CharacterBuff, 24> keys = {
        CHARACTER_BUFF_RESIST_AIR, CHARACTER_BUFF_BLESS, CHARACTER_BUFF_RESIST_BODY, CHARACTER_BUFF_RESIST_EARTH,
        CHARACTER_BUFF_FATE, CHARACTER_BUFF_RESIST_FIRE, CHARACTER_BUFF_HAMMERHANDS, CHARACTER_BUFF_HASTE,
        CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_RESIST_MIND, CHARACTER_BUFF_PAIN_REFLECTION, CHARACTER_BUFF_PRESERVATION,
        CHARACTER_BUFF_REGENERATION, CHARACTER_BUFF_SHIELD, CHARACTER_BUFF_STONESKIN, CHARACTER_BUFF_ACCURACY,
        CHARACTER_BUFF_ENDURANCE, CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_LUCK, CHARACTER_BUFF_STRENGTH,
        CHARACTER_BUFF_PERSONALITY, CHARACTER_BUFF_SPEED, CHARACTER_BUFF_RESIST_WATER, CHARACTER_BUFF_WATER_WALK,
    };
    Character character;
    character.name = "unowned identity";
    character.health = 901;
    character.mana = 733;
    character.mm8Biography = "unowned biography";
    // Applying the detached group must not release an old overlay through a global overlay manager.
    character.pCharacterBuffs[CHARACTER_BUFF_BLESS].overlayId = 65535;
    applyMM8CharacterBuffs(fields, &character);
    for (size_t i = 0; i < keys.size(); ++i) {
        SCOPED_TRACE(i);
        const SpellBuff &buff = character.pCharacterBuffs[keys[i]];
        EXPECT_EQ(buff.expireTime.ticks(), fields.buffs[i].expireTimeTicks);
        EXPECT_EQ(buff.power, fields.buffs[i].power);
        EXPECT_EQ(std::to_underlying(buff.skillMastery), fields.buffs[i].mastery);
        EXPECT_EQ(buff.caster, 0);
        EXPECT_EQ(buff.overlayId, fields.buffs[i].overlayId);
        EXPECT_FALSE(buff.isGM);
    }
    EXPECT_EQ(character.pCharacterBuffs[CHARACTER_BUFF_WATER_WALK].power, fields.buffs[23].power); // Water Breathing.
    EXPECT_EQ(character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].power, fields.buffs[24].power);
    EXPECT_EQ(character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE].power, fields.buffs[25].power);
    EXPECT_EQ(character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].power, 65535);
    EXPECT_EQ(character.name, "unowned identity");
    EXPECT_EQ(character.health, 901);
    EXPECT_EQ(character.mana, 733);
    EXPECT_EQ(character.mm8Biography, "unowned biography");
    EXPECT_EQ(captureMM8CharacterBuffs(character), fields);
}

UNIT_TEST(MM8CharacterBuffs, CapturedEditsPreserveEveryUnownedByteAndAllowBackingAliases) {
    const auto fields = supportedBuffs();
    MM8CharacterRecord original = opaqueBuffRecord();
    replaceMM8CharacterBuffs(fields, &original);
    const std::string before = buffRecordBytes(original);
    Character character;
    applyMM8CharacterBuffs(readMM8CharacterBuffs(original), &character);
    MM8CharacterRecord result = original;
    replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &result);
    EXPECT_EQ(buffRecordBytes(result), before);
    character.pCharacterBuffs[CHARACTER_BUFF_WATER_WALK].power = 65535;
    character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].expireTime = Time::fromTicks(0);
    character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].skillMastery = MASTERY_GRANDMASTER;
    auto expected = fields;
    expected.buffs[23].power = 65535;
    expected.buffs[24].expireTimeTicks = 0;
    expected.buffs[26].mastery = 4;
    MM8CharacterRecord expectedRecord = original;
    replaceMM8CharacterBuffs(expected, &expectedRecord);
    replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &result);
    EXPECT_EQ(buffRecordBytes(result), buffRecordBytes(expectedRecord));
    const std::string after = buffRecordBytes(result);
    EXPECT_EQ(after.substr(0, 0x1A34), before.substr(0, 0x1A34));
    EXPECT_EQ(after.substr(0x1BE4), before.substr(0x1BE4));
}

UNIT_TEST(MM8CharacterBuffs, LateUnsupportedNativeMetadataRefusesBeforeAnyRuntimePublication) {
    const auto valid = supportedBuffs();
    const std::vector<std::function<void(MM8CharacterBuff *)>> changes = {
        [](auto *buff) { buff->expireTimeTicks = -1; },
        [](auto *buff) { buff->expireTimeTicks = std::numeric_limits<int64_t>::min(); },
        [](auto *buff) { buff->mastery = 5; },
        [](auto *buff) { buff->mastery = 65535; },
        [](auto *buff) { buff->caster = 1; },
        [](auto *buff) { buff->caster = 50; },
        [](auto *buff) { buff->caster = 255; },
        [](auto *buff) { buff->flags = 1; },
        [](auto *buff) { buff->flags = 128; },
        [](auto *buff) { buff->flags = 255; },
        [](auto *buff) { buff->overlayId = 1; },
        [](auto *buff) { buff->overlayId = 65535; },
    };
    for (size_t i = 0; i < changes.size(); ++i) {
        SCOPED_TRACE(i);
        auto unsupported = valid;
        changes[i](&unsupported.buffs[26]);
        Character destination;
        applyMM8CharacterBuffs(valid, &destination);
        destination.name = "unchanged";
        destination.health = 1234;
        destination.pCharacterBuffs[CHARACTER_BUFF_BLESS].overlayId = 65535;
        const auto before = buffSignatures(destination);
        EXPECT_THROW(applyMM8CharacterBuffs(unsupported, &destination), Exception);
        EXPECT_EQ(buffSignatures(destination), before);
        EXPECT_EQ(destination.name, "unchanged");
        EXPECT_EQ(destination.health, 1234);
        MM8CharacterRecord raw = opaqueBuffRecord();
        replaceMM8CharacterBuffs(unsupported, &raw);
        EXPECT_EQ(readMM8CharacterBuffs(raw), unsupported); // A semantic refusal never prohibits raw preservation.
    }
}

UNIT_TEST(MM8CharacterBuffs, LateRuntimeCounterpartsRefuseWithoutChangingSourceOrNativeDestination) {
    const auto fields = supportedBuffs();
    const std::vector<std::function<void(SpellBuff *)>> changes = {
        [](auto *buff) { buff->expireTime = Time::fromTicks(-1); },
        [](auto *buff) { buff->expireTime = Time::fromTicks(std::numeric_limits<int64_t>::min()); },
        [](auto *buff) { buff->skillMastery = static_cast<Mastery>(-1); },
        [](auto *buff) { buff->skillMastery = static_cast<Mastery>(5); },
        [](auto *buff) { buff->skillMastery = static_cast<Mastery>(65535); },
        [](auto *buff) { buff->caster = -1; },
        [](auto *buff) { buff->caster = 1; },
        [](auto *buff) { buff->caster = 50; },
        [](auto *buff) { buff->caster = 256; },
        [](auto *buff) { buff->isGM = true; },
        [](auto *buff) { buff->overlayId = 1; },
        [](auto *buff) { buff->overlayId = 65535; },
    };
    for (size_t i = 0; i < changes.size(); ++i) {
        SCOPED_TRACE(i);
        Character character;
        applyMM8CharacterBuffs(fields, &character);
        changes[i](&character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM]);
        const auto before = buffSignatures(character);
        auto output = opaqueBuffRecord();
        const std::string nativeBefore = buffRecordBytes(output);
        EXPECT_THROW(replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &output), Exception);
        EXPECT_EQ(buffRecordBytes(output), nativeBefore);
        EXPECT_EQ(buffSignatures(character), before);
    }
}

UNIT_TEST(MM8CharacterBuffs, UnsupportedMetadataCannotHideInWaterBreathingOrLegacySlots) {
    const auto valid = supportedBuffs();
    for (int slot : {0, 23, 24, 25, 26}) {
        SCOPED_TRACE(slot);
        auto fields = valid;
        fields.buffs[slot].flags = 1;
        Character character;
        applyMM8CharacterBuffs(valid, &character);
        const auto before = buffSignatures(character);
        EXPECT_THROW(applyMM8CharacterBuffs(fields, &character), Exception);
        EXPECT_EQ(buffSignatures(character), before);
    }
    Character character;
    applyMM8CharacterBuffs(valid, &character);
    character.pCharacterBuffs[CHARACTER_BUFF_WATER_WALK].caster = -1;
    EXPECT_THROW(captureMM8CharacterBuffs(character), Exception);
    character.pCharacterBuffs[CHARACTER_BUFF_WATER_WALK].caster = 0;
    character.pCharacterBuffs[CHARACTER_BUFF_RESIST_AIR].isGM = true;
    EXPECT_THROW(captureMM8CharacterBuffs(character), Exception);
}

UNIT_TEST(MM8CharacterBuffs, HammerhandsFullOverlayWordSurvivesWithoutPhysicalHandleReinterpretation) {
    for (uint16_t overlay : {0, 1, 50, 51, 32768, 65535}) {
        SCOPED_TRACE(overlay);
        auto fields = supportedBuffs();
        fields.buffs[6].overlayId = overlay;
        fields.buffs[6].power = 65535;
        fields.buffs[6].expireTimeTicks = 0; // Dormant data is not automatically a reset-shaped value.
        MM8CharacterRecord original = opaqueBuffRecord();
        replaceMM8CharacterBuffs(fields, &original);
        Character character;
        applyMM8CharacterBuffs(fields, &character);
        EXPECT_EQ(character.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS].overlayId, overlay);
        EXPECT_EQ(captureMM8CharacterBuffs(character), fields);
        MM8CharacterRecord alias = original;
        replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &alias);
        EXPECT_EQ(buffRecordBytes(alias), buffRecordBytes(original));
    }
    for (size_t slot = 0; slot < 27; ++slot) {
        if (slot == 6)
            continue;
        auto fields = supportedBuffs();
        fields.buffs[slot].overlayId = 1;
        Character character;
        applyMM8CharacterBuffs(supportedBuffs(), &character);
        const auto before = buffSignatures(character);
        EXPECT_THROW(applyMM8CharacterBuffs(fields, &character), Exception) << slot;
        EXPECT_EQ(buffSignatures(character), before);
    }
}

UNIT_TEST(MM8CharacterBuffs, ExactRuntimeResetAndExpiryShapesCaptureAllTwentySevenWithoutMutatingSource) {
    MM8CharacterRecord original = opaqueBuffRecord();
    replaceMM8CharacterBuffs(supportedBuffs(), &original);
    Character character;
    applyMM8CharacterBuffs(supportedBuffs(), &character);
    character.name = "lifecycle owner";
    for (SpellBuff &buff : character.pCharacterBuffs)
        buff = SpellBuff();
    for (SpellBuff &buff : character.mm8CharacterBuffs)
        buff = SpellBuff();
    const auto resetBefore = buffSignatures(character);
    EXPECT_EQ(captureMM8CharacterBuffs(character), MM8CharacterBuffs());
    EXPECT_EQ(buffSignatures(character), resetBefore);
    MM8CharacterRecord captured = original;
    replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &captured);
    MM8CharacterRecord expected = original;
    replaceMM8CharacterBuffs(MM8CharacterBuffs(), &expected);
    EXPECT_EQ(buffRecordBytes(captured), buffRecordBytes(expected));
    // A native apply gives every slot the supported literal caster0, independently of roster identity.
    applyMM8CharacterBuffs(supportedBuffs(), &character);
    auto expire = [](SpellBuff *buff) {
        buff->expireTime = Time::fromTicks(-1);
        buff->power = 0;
        buff->skillMastery = MASTERY_NONE;
        buff->overlayId = 0;
    };
    for (SpellBuff &buff : character.pCharacterBuffs)
        expire(&buff);
    for (SpellBuff &buff : character.mm8CharacterBuffs)
        expire(&buff);
    const auto expiredBefore = buffSignatures(character);
    EXPECT_EQ(captureMM8CharacterBuffs(character), MM8CharacterBuffs());
    EXPECT_EQ(buffSignatures(character), expiredBefore);
    EXPECT_EQ(character.name, "lifecycle owner");
}

UNIT_TEST(MM8CharacterBuffs, PartialResetOrExpiryCannotNormalizeUnknownMetadataOrPublishEarlierEdits) {
    using Mutation = std::function<void(SpellBuff *)>;
    const std::vector<Mutation> mutations = {
        [](auto *b) { b->caster = -1; }, // Reset-then-expiry cannot be a retained native expiry signature.
        [](auto *b) { b->caster = -2; },
        [](auto *b) { b->caster = 1; },
        [](auto *b) { b->isGM = true; },
        [](auto *b) { b->expireTime = Time::fromTicks(-2); },
        [](auto *b) { b->power = 1; },
        [](auto *b) { b->skillMastery = MASTERY_NOVICE; },
        [](auto *b) { b->overlayId = 65535; },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        Character character;
        applyMM8CharacterBuffs(supportedBuffs(), &character);
        character.pCharacterBuffs[CHARACTER_BUFF_RESIST_AIR].power = 7;
        auto &buff = character.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS];
        buff = SpellBuff();
        buff.expireTime = Time::fromTicks(-1);
        buff.caster = 0;
        mutations[i](&buff);
        const auto before = buffSignatures(character);
        MM8CharacterRecord destination = opaqueBuffRecord();
        const std::string original = buffRecordBytes(destination);
        EXPECT_THROW(replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &destination), Exception);
        EXPECT_EQ(buffRecordBytes(destination), original);
        EXPECT_EQ(buffSignatures(character), before);
    }
    // Caster-1 is accepted only with the exact full reset payload, never as an active/dormant metadata shortcut.
    const std::vector<Mutation> partialResets = {
        [](auto *b) { b->power = 1; },
        [](auto *b) { b->skillMastery = MASTERY_NOVICE; },
        [](auto *b) { b->overlayId = 1; },
        [](auto *b) { b->isGM = true; },
    };
    for (const Mutation &mutation : partialResets) {
        Character character;
        applyMM8CharacterBuffs(supportedBuffs(), &character);
        auto &buff = character.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS];
        buff = SpellBuff();
        mutation(&buff);
        EXPECT_THROW(captureMM8CharacterBuffs(character), Exception);
    }
}
