#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static MM8CharacterRecord patternedRecord(unsigned int seed) {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 0xFF);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

static void writeExpected(std::string *bytes, size_t offset, uint16_t value) {
    (*bytes)[offset] = static_cast<char>(value & 0xFF);
    (*bytes)[offset + 1] = static_cast<char>(value >> 8);
}

static MM8CharacterResistances supportedFields() {
    MM8CharacterResistances fields;
    fields.base.fill(65535); // Unowned words must never trigger the signed runtime refusal.
    fields.bonus.fill(32768);
    for (size_t index : {0u, 1u, 2u, 3u, 5u, 6u, 7u, 8u, 9u, 10u}) {
        fields.base[index] = 10 + index;
        fields.bonus[index] = 100 + index;
    }
    return fields;
}

static Character sentinelCharacter() {
    Character result;
    result.name = "Untouched name";
    result.mm8Biography = "Unowned text survives this partial group";
    result.health = 1234;
    result.sResPhysicalBase = -400;
    result.sResMagicBase = -401;
    result.sResLightBase = -402;
    result.sResDarkBase = -403;
    result.sResPhysicalBonus = -410;
    result.sResMagicBonus = -411;
    result.sResLightBonus = -412;
    result.sResDarkBonus = -413;
    return result;
}

static std::array<int16_t, 22> runtimeValues(const Character &character) {
    return {character.sResFireBase, character.sResAirBase, character.sResWaterBase, character.sResEarthBase,
            character.sResPhysicalBase, character.sResMagicBase, character.sResSpiritBase, character.sResMindBase,
            character.sResBodyBase, character.sResLightBase, character.sResDarkBase,
            character.sResFireBonus, character.sResAirBonus, character.sResWaterBonus, character.sResEarthBonus,
            character.sResPhysicalBonus, character.sResMagicBonus, character.sResSpiritBonus, character.sResMindBonus,
            character.sResBodyBonus, character.sResLightBonus, character.sResDarkBonus};
}

UNIT_TEST(MM8CharacterResistances, RawBanksRoundTripArbitraryBitsAndOnlySelectedWordChanges) {
    for (unsigned int seed = 0; seed < 4; ++seed) {
        auto record = patternedRecord(seed);
        const std::string original = bytesOf(record);
        const auto fields = readMM8CharacterResistances(record);
        replaceMM8CharacterResistances(fields, &record);
        EXPECT_EQ(bytesOf(record), original);
        for (size_t index = 0; index < 11; ++index) {
            for (bool bonus : {false, true}) {
                for (uint16_t value : {0, 32767, 32768, 65535}) {
                    auto changed = fields;
                    (bonus ? changed.bonus : changed.base)[index] = value;
                    replaceMM8CharacterResistances(changed, &record);
                    std::string expected = original;
                    writeExpected(&expected, (bonus ? 0x1A1E : 0x1A08) + 2 * index, value);
                    EXPECT_EQ(bytesOf(record), expected);
                    EXPECT_EQ(readMM8CharacterResistances(record), changed);
                }
            }
        }
    }
}

UNIT_TEST(MM8CharacterResistances, ApplyMapsAllTenStoragePairsWithIndependentSpiritAndBodyAndPreservesPhysical) {
    auto record = patternedRecord(19);
    const auto fields = supportedFields();
    replaceMM8CharacterResistances(fields, &record);
    Character destination = sentinelCharacter();
    applyMM8CharacterResistances(record, &destination);
    EXPECT_EQ(runtimeValues(destination), (std::array<int16_t, 22>{
        10, 11, 12, 13, -400, 15, 16, 17, 18, 19, 20,
        100, 101, 102, 103, -410, 105, 106, 107, 108, 109, 110}));
    EXPECT_NE(destination.sResSpiritBase, destination.sResBodyBase);
    EXPECT_NE(destination.sResSpiritBonus, destination.sResBodyBonus);
    EXPECT_EQ(destination.name, "Untouched name");
    EXPECT_EQ(destination.mm8Biography, "Unowned text survives this partial group");
    EXPECT_EQ(destination.health, 1234);
    EXPECT_EQ(readMM8CharacterResistances(record), fields);
}

UNIT_TEST(MM8CharacterResistances, CaptureOwnsOnlyTwentyWordsAndSupportsAliasedOriginalDestination) {
    auto record = patternedRecord(31);
    const std::string original = bytesOf(record);
    Character source = sentinelCharacter();
    source.sResFireBase = 0;
    source.sResAirBase = 32767;
    source.sResWaterBase = 2;
    source.sResEarthBase = 3;
    source.sResSpiritBase = 4;
    source.sResMindBase = 5;
    source.sResBodyBase = 6;
    source.sResFireBonus = 7;
    source.sResAirBonus = 8;
    source.sResWaterBonus = 9;
    source.sResEarthBonus = 10;
    source.sResSpiritBonus = 11;
    source.sResMindBonus = 12;
    source.sResBodyBonus = 32767;
    source.sResMagicBase = 13;
    source.sResLightBase = 14;
    source.sResDarkBase = 15;
    source.sResMagicBonus = 16;
    source.sResLightBonus = 17;
    source.sResDarkBonus = 18;
    std::string expected = original;
    for (const auto &[index, base, bonus] : std::array<std::array<uint16_t, 3>, 10>{{
            {0, 0, 7}, {1, 32767, 8}, {2, 2, 9}, {3, 3, 10}, {5, 13, 16},
            {6, 4, 11}, {7, 5, 12}, {8, 6, 32767}, {9, 14, 17}, {10, 15, 18}}}) {
        writeExpected(&expected, 0x1A08 + 2 * index, base);
        writeExpected(&expected, 0x1A1E + 2 * index, bonus);
    }
    const auto before = runtimeValues(source);
    captureMM8CharacterResistances(source, record, &record);
    EXPECT_EQ(bytesOf(record), expected);
    EXPECT_EQ(runtimeValues(source), before);
    Character restored = sentinelCharacter();
    applyMM8CharacterResistances(record, &restored);
    EXPECT_EQ(runtimeValues(restored), before);
}

UNIT_TEST(MM8CharacterResistances, ExtraEvtStorageUsesAuditedOffsetsWithoutOwningLegacyBytesOrPhysical) {
    auto record = patternedRecord(37);
    replaceMM8CharacterResistances(supportedFields(), &record);
    std::string native = bytesOf(record);
    // Explicit primary EVT offsets, independent of the raw bank's index arithmetic.
    writeExpected(&native, 0x1A12, 1); // Numeric Magic base selector0x38.
    writeExpected(&native, 0x1A28, 257); // Numeric Magic bonus selector0x43.
    writeExpected(&native, 0x1A1A, 0); // Numeric Light base selector0x35.
    writeExpected(&native, 0x1A30, 511); // Numeric Light bonus selector0x40.
    writeExpected(&native, 0x1A1C, 32767); // Numeric Dark base selector0x36.
    writeExpected(&native, 0x1A32, 32766); // Numeric Dark bonus selector0x41.
    deserialize(Blob::fromString(native), &record);
    Character runtime = sentinelCharacter();
    runtime._some_attack_bonus = 1;
    runtime._melee_dmg_bonus = 2;
    runtime._ranged_atk_bonus = 3;
    runtime._ranged_dmg_bonus = 4;
    runtime.uFullHealthBonus = 5;
    runtime._health_related = 6;
    runtime.uFullManaBonus = 7;
    runtime._mana_related = 8;
    runtime.uNumFireSpikeCasts = 9;
    applyMM8CharacterResistances(record, &runtime);
    EXPECT_EQ(runtime.sResMagicBase, 1);
    EXPECT_EQ(runtime.sResMagicBonus, 257);
    EXPECT_EQ(runtime.sResLightBase, 0);
    EXPECT_EQ(runtime.sResLightBonus, 511);
    EXPECT_EQ(runtime.sResDarkBase, 32767);
    EXPECT_EQ(runtime.sResDarkBonus, 32766);
    EXPECT_EQ(runtime.sResPhysicalBase, -400);
    EXPECT_EQ(runtime.sResPhysicalBonus, -410);
    EXPECT_EQ(runtime._some_attack_bonus, 1);
    EXPECT_EQ(runtime._melee_dmg_bonus, 2);
    EXPECT_EQ(runtime._ranged_atk_bonus, 3);
    EXPECT_EQ(runtime._ranged_dmg_bonus, 4);
    EXPECT_EQ(runtime.uFullHealthBonus, 5);
    EXPECT_EQ(runtime._health_related, 6);
    EXPECT_EQ(runtime.uFullManaBonus, 7);
    EXPECT_EQ(runtime._mana_related, 8);
    EXPECT_EQ(runtime.uNumFireSpikeCasts, 9);
    captureMM8CharacterResistances(runtime, record, &record);
    EXPECT_EQ(bytesOf(record), native); // Includes high-bit index4 and every unrelated byte.
}

UNIT_TEST(MM8CharacterResistances, EveryOwnedNativeWordAcceptsFullUnsignedRangeWithoutChangingSources) {
    auto record = patternedRecord(41);
    const auto fields = supportedFields();
    for (size_t index : {0u, 1u, 2u, 3u, 5u, 6u, 7u, 8u, 9u, 10u}) {
        for (bool bonus : {false, true}) {
            for (uint16_t value : {0, 32767, 32768, 65000, 65535}) {
                auto edited = fields;
                (bonus ? edited.bonus : edited.base)[index] = value;
                replaceMM8CharacterResistances(edited, &record);
                const std::string rawBefore = bytesOf(record);
                Character destination = sentinelCharacter();
                applyMM8CharacterResistances(record, &destination);
                EXPECT_EQ(destination.name, "Untouched name");
                EXPECT_EQ(destination.health, 1234);
                EXPECT_EQ(destination.sResPhysicalBase, -400);
                EXPECT_EQ(destination.sResPhysicalBonus, -410);
                auto captured = patternedRecord(42);
                captureMM8CharacterResistances(destination, record, &captured);
                EXPECT_EQ(bytesOf(captured), rawBefore);
                EXPECT_EQ(bytesOf(record), rawBefore);
            }
        }
    }
}

UNIT_TEST(MM8CharacterResistances, EverySignedRuntimePatternCapturesExactUnsignedWordWithAliasedOutput) {
    struct Field { int16_t Character::*member; size_t offset; };
    const std::array<Field, 20> fields = {{
        {&Character::sResFireBase, 0x1A08}, {&Character::sResAirBase, 0x1A0A},
        {&Character::sResWaterBase, 0x1A0C}, {&Character::sResEarthBase, 0x1A0E},
        {&Character::sResMagicBase, 0x1A12}, {&Character::sResSpiritBase, 0x1A14},
        {&Character::sResMindBase, 0x1A16}, {&Character::sResBodyBase, 0x1A18},
        {&Character::sResLightBase, 0x1A1A}, {&Character::sResDarkBase, 0x1A1C},
        {&Character::sResFireBonus, 0x1A1E}, {&Character::sResAirBonus, 0x1A20},
        {&Character::sResWaterBonus, 0x1A22}, {&Character::sResEarthBonus, 0x1A24},
        {&Character::sResMagicBonus, 0x1A28}, {&Character::sResSpiritBonus, 0x1A2A},
        {&Character::sResMindBonus, 0x1A2C}, {&Character::sResBodyBonus, 0x1A2E},
        {&Character::sResLightBonus, 0x1A30}, {&Character::sResDarkBonus, 0x1A32},
    }};
    auto original = patternedRecord(53);
    replaceMM8CharacterResistances(supportedFields(), &original);
    Character source = sentinelCharacter();
    applyMM8CharacterResistances(original, &source);
    for (const auto &field : fields) {
        for (int16_t value : {-1, -32768, -536, 0, 32767}) {
            Character edited = source;
            edited.*field.member = value;
            auto expected = bytesOf(original);
            writeExpected(&expected, field.offset, mm8::resistanceWord(value));
            const auto runtimeBefore = runtimeValues(edited);
            auto aliased = original;
            captureMM8CharacterResistances(edited, aliased, &aliased);
            EXPECT_EQ(bytesOf(aliased), expected);
            EXPECT_EQ(runtimeValues(edited), runtimeBefore);
            Character restored = sentinelCharacter();
            applyMM8CharacterResistances(aliased, &restored);
            EXPECT_EQ(runtimeValues(restored), runtimeBefore);
        }
    }
}
