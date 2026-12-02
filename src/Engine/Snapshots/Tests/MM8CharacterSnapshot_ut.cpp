#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"

#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string recordBytes(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static MM8CharacterRecord readRecord(std::string bytes) {
    MM8CharacterRecord record;
    deserialize(Blob::fromString(std::move(bytes)), &record);
    return record;
}

static MM8CharacterRecord progressionFixture() {
    std::string raw(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < raw.size(); ++i)
        raw[i] = static_cast<char>((i * 17 + 53) % 256);
    raw.replace(0x378, 39 * 2, std::string(39 * 2, '\0'));
    raw.replace(0x406, 132, std::string(132, '\0'));
    MM8CharacterRecord result = readRecord(std::move(raw));
    result.setName("Native retained identity");
    result.setBiography("Native retained biography");
    result.setRosterReceiptBit(449);
    result.setClassType(CLASS_MM8_GREAT_WYRM);
    result.setExperience(0x100000003LL);
    result.setHealth(-17);
    result.setMana(123);
    result.setSkillPoints(51);
    result.setBaseLevel(42);
    result.setLevelBonus(-7);
    result.setSpellbookPage(11);
    result.setQuickSpell(SPELL_DRAGON_WING_BUFFET);
    for (int native = 0; native < 39; ++native)
        result.setSkill(*mm8::engineSkill(native), CombinedSkillValue(native % 63 + 1,
            static_cast<Mastery>(native % 4 + std::to_underlying(MASTERY_NOVICE))));
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native))
            result.setSpellKnown(*spell, native % 3 == 0 || native == 56 || native == 82 || native == 96 || native == 125);
    return result;
}

UNIT_TEST(MM8CharacterSnapshot, NativeProgressionAppliesToDetachedCharacterAndCapturesOverOriginalBacking) {
    const MM8CharacterRecord native = progressionFixture();
    const std::string original = recordBytes(native);
    Character character;
    character._stats[ATTRIBUTE_MIGHT] = 765;
    character.sResMagicBase = 88;
    character.conditions.set(CONDITION_POISON_SEVERE, Time::fromTicks(53));
    character._characterEventBits.set(27);
    character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].power = 33;
    character.lastOpenedSpellbookPage = MAGIC_SCHOOL_WATER;
    character.setSkillValue(SKILL_DIPLOMACY, CombinedSkillValue::novice(2));
    character.setSpellKnown(SPELL_LIGHT_SUMMON_ELEMENTAL);
    character.mm8ClassForm = mm8::ClassFormRef{"test:stale-destination-form", 2};
    character.mm8Appearance = mm8test::appearanceChoice();
    character.mm8PreviousAppearance = mm8test::appearanceChoice(true);
    applyMM8CharacterProgression(native, &character);
    EXPECT_FALSE(character.mm8ClassForm);
    EXPECT_FALSE(character.mm8Appearance);
    EXPECT_FALSE(character.mm8PreviousAppearance);
    EXPECT_EQ(character.name, native.name());
    EXPECT_EQ(character.mm8Biography, native.biography());
    EXPECT_EQ(character.mm8RosterReceiptBit, 449);
    EXPECT_EQ(character.classType, CLASS_MM8_GREAT_WYRM);
    EXPECT_EQ(character.experience, 0x100000003ULL);
    EXPECT_EQ(character.health, -17);
    EXPECT_EQ(character.mana, 123);
    EXPECT_EQ(character.uSkillPoints, 51);
    EXPECT_EQ(character.uLevel, 42);
    EXPECT_EQ(character.sLevelModifier, -7);
    EXPECT_EQ(character.mm8SpellbookPage, 11);
    EXPECT_EQ(character.uQuickSpell, SPELL_DRAGON_WING_BUFFET);
    for (int number = 0; number < 39; ++number) {
        const Skill skill = *mm8::engineSkill(number);
        EXPECT_EQ(character.getSkillValue(skill), native.skill(skill));
    }
    for (int number = 1; number <= 132; ++number)
        if (const auto spell = mm8::engineSpell(number))
            EXPECT_EQ(character.knowsSpell(*spell), native.knowsSpell(*spell));
    EXPECT_EQ(character.getSkillValue(SKILL_DIPLOMACY), CombinedSkillValue::none());
    EXPECT_EQ(character.getSkillValue(SKILL_CLUB), CombinedSkillValue::novice());
    EXPECT_EQ(character.getSkillValue(SKILL_MISC), CombinedSkillValue::novice());
    EXPECT_FALSE(character.knowsSpell(SPELL_LIGHT_SUMMON_ELEMENTAL));
    EXPECT_FALSE(character.knowsSpell(SPELL_DARK_SACRIFICE));
    // These fields belong to separate adapters and must survive this partial application unchanged.
    EXPECT_EQ(character._stats[ATTRIBUTE_MIGHT], 765);
    EXPECT_EQ(character.sResMagicBase, 88);
    EXPECT_EQ(character.conditions.get(CONDITION_POISON_SEVERE), Time::fromTicks(53));
    EXPECT_TRUE(character._characterEventBits[27]);
    EXPECT_EQ(character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].power, 33);
    EXPECT_EQ(character.lastOpenedSpellbookPage, MAGIC_SCHOOL_WATER);
    MM8CharacterRecord captured;
    captureMM8CharacterProgression(character, native, &captured);
    EXPECT_EQ(recordBytes(captured), original);

    character.name = "changed";
    character.mm8Biography = "revised";
    character.mm8RosterReceiptBit = -123;
    character.experience += 17;
    character.setSpellKnown(SPELL_LIGHT_SUMMON_WISP, false);
    MM8CharacterRecord expected = native;
    expected.setName(character.name);
    expected.setBiography(character.mm8Biography);
    expected.setRosterReceiptBit(-123);
    expected.setExperience(character.experience);
    expected.setSpellKnown(SPELL_LIGHT_SUMMON_WISP, false);
    captureMM8CharacterProgression(character, captured, &captured); // Backing/output alias is supported.
    EXPECT_EQ(recordBytes(captured), recordBytes(expected));
    EXPECT_EQ(recordBytes(native), original);
}

UNIT_TEST(MM8CharacterSnapshot, NativeValuesWithoutRuntimeRepresentationLeaveDestinationUnchanged) {
    const MM8CharacterRecord valid = progressionFixture();
    using Mutation = std::function<void(MM8CharacterRecord *)>;
    const std::array<Mutation, 3> mutations = {
        [](auto *record) { record->setExperience(-1); },
        [](auto *record) { record->setBaseLevel(-1); },
        [](auto *record) { record->setSkillPoints(UINT32_MAX); },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        MM8CharacterRecord unsupported = valid;
        mutations[i](&unsupported);
        Character destination;
        applyMM8CharacterProgression(valid, &destination);
        destination.name = "unchanged";
        destination.mm8Biography = "unchanged biography";
        destination.health = 777;
        MM8CharacterRecord before;
        captureMM8CharacterProgression(destination, valid, &before);
        EXPECT_THROW(applyMM8CharacterProgression(unsupported, &destination), Exception);
        MM8CharacterRecord after;
        captureMM8CharacterProgression(destination, valid, &after);
        EXPECT_EQ(recordBytes(after), recordBytes(before));
    }
    // A learned bit in a native racial slot with no supported spell meaning must not be silently discarded.
    std::string raw = recordBytes(valid);
    raw[0x406 + 104 - 1] = 1;
    MM8CharacterRecord unsupported = readRecord(raw);
    Character destination;
    destination.name = "unchanged";
    EXPECT_THROW(applyMM8CharacterProgression(unsupported, &destination), Exception);
    EXPECT_EQ(destination.name, "unchanged");
}

UNIT_TEST(MM8CharacterSnapshot, RuntimeValuesWithoutNativeRepresentationLeaveOutputAndBackingUnchanged) {
    const MM8CharacterRecord backing = progressionFixture();
    const std::string original = recordBytes(backing);
    using Mutation = std::function<void(Character *)>;
    const std::array<Mutation, 17> mutations = {
        [](auto *c) { c->experience = std::numeric_limits<uint64_t>::max(); },
        [](auto *c) { c->uLevel = 32768; },
        [](auto *c) { c->uSkillPoints = -1; },
        [](auto *c) { c->classType = CLASS_KNIGHT; },
        [](auto *c) { c->name = std::string(32, 'x'); },
        [](auto *c) { c->mm8Biography = std::string(650, 'x'); },
        [](auto *c) { c->mm8RosterReceiptBit = 32768; },
        [](auto *c) { c->setSkillValue(SKILL_DIPLOMACY, CombinedSkillValue::novice()); },
        [](auto *c) { c->setSkillValue(SKILL_CLUB, CombinedSkillValue::novice(2)); },
        [](auto *c) { c->setSpellKnown(SPELL_LIGHT_SUMMON_ELEMENTAL); },
        [](auto *c) { c->setSpellKnown(SPELL_DARK_SACRIFICE); },
        [](auto *c) { c->uQuickSpell = SPELL_DRAGON_RANGED_ATTACK; },
        [](auto *c) { c->uQuickSpell = SPELL_MM8_CANNONBALL; },
        [](auto *c) { c->mm8SpellbookPage = 12; },
        [](auto *c) { c->mm8ClassForm = mm8::ClassFormRef{"test:uncaptured-form", 9}; },
        [](auto *c) { c->mm8Appearance = mm8test::appearanceChoice(); },
        [](auto *c) { c->mm8PreviousAppearance = mm8test::appearanceChoice(true); },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        Character character;
        applyMM8CharacterProgression(backing, &character);
        mutations[i](&character);
        MM8CharacterRecord output;
        const std::string previous = recordBytes(output);
        EXPECT_THROW(captureMM8CharacterProgression(character, backing, &output), Exception);
        EXPECT_EQ(recordBytes(output), previous);
        EXPECT_EQ(recordBytes(backing), original);
    }
}

UNIT_TEST(MM8CharacterSnapshot, AttributesUseNativeSignedWidthsAndSpeedAccuracyOrderWithoutTouchingOtherGroups) {
    std::string raw = recordBytes(progressionFixture());
    // Write the native order directly so the test does not reproduce the accessor's semantic order.
    constexpr std::array<int, 7> bases = {-32768, -31, -1, 0, 123, 456, 32767};
    for (size_t i = 0; i < bases.size(); ++i) {
        const uint16_t base = static_cast<uint16_t>(bases[i]);
        const uint16_t bonus = static_cast<uint16_t>(-static_cast<int>(i) - 1);
        raw[0x354 + 4 * i] = static_cast<char>(base & 0xFF);
        raw[0x355 + 4 * i] = static_cast<char>(base >> 8);
        raw[0x356 + 4 * i] = static_cast<char>(bonus & 0xFF);
        raw[0x357 + 4 * i] = static_cast<char>(bonus >> 8);
    }
    MM8CharacterRecord backing = readRecord(raw);
    backing.setArmorClassBonus(-321);
    backing.setAgeBonus(32767);
    backing.setBirthYear(INT32_MIN);
    const std::string original = recordBytes(backing);
    Character character;
    character.name = "unowned identity";
    character.health = 987;
    character.sResLightBase = 123;
    applyMM8CharacterAttributes(backing, &character);
    constexpr std::array<Attribute, 7> nativeOrder = {
        ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE,
        ATTRIBUTE_SPEED, ATTRIBUTE_ACCURACY, ATTRIBUTE_LUCK,
    };
    for (size_t i = 0; i < nativeOrder.size(); ++i) {
        EXPECT_EQ(character._stats[nativeOrder[i]], bases[i]);
        EXPECT_EQ(character._statBonuses[nativeOrder[i]], -static_cast<int>(i) - 1);
    }
    EXPECT_EQ(character._stats[ATTRIBUTE_SPEED], 123);
    EXPECT_EQ(character._stats[ATTRIBUTE_ACCURACY], 456);
    EXPECT_EQ(character._statBonuses[ATTRIBUTE_SPEED], -5);
    EXPECT_EQ(character._statBonuses[ATTRIBUTE_ACCURACY], -6);
    EXPECT_EQ(character.sACModifier, -321);
    EXPECT_EQ(character.sAgeModifier, 32767);
    EXPECT_EQ(character.uBirthYear, INT32_MIN);
    EXPECT_EQ(character.name, "unowned identity");
    EXPECT_EQ(character.health, 987);
    EXPECT_EQ(character.sResLightBase, 123);
    MM8CharacterRecord captured;
    captureMM8CharacterAttributes(character, backing, &captured);
    EXPECT_EQ(recordBytes(captured), original);
    character._stats[ATTRIBUTE_ACCURACY] = 32768;
    EXPECT_THROW(captureMM8CharacterAttributes(character, captured, &captured), Exception);
    EXPECT_EQ(recordBytes(captured), original);
    character._stats[ATTRIBUTE_ACCURACY] = 456;
    character._statBonuses[ATTRIBUTE_LUCK] = -32769;
    EXPECT_THROW(captureMM8CharacterAttributes(character, captured, &captured), Exception);
    EXPECT_EQ(recordBytes(captured), original);
}

UNIT_TEST(MM8CharacterSnapshot, NativeAttributeAccessorsRefuseBadIdentifiersAndNarrowingWithoutChangingBytes) {
    MM8CharacterRecord record = progressionFixture();
    const std::string original = recordBytes(record);
    for (Attribute attribute : allStatAttributes()) {
        EXPECT_THROW(record.setBaseAttribute(attribute, -32769), Exception);
        EXPECT_THROW(record.setBaseAttribute(attribute, 32768), Exception);
        EXPECT_THROW(record.setAttributeBonus(attribute, -32769), Exception);
        EXPECT_THROW(record.setAttributeBonus(attribute, 32768), Exception);
        EXPECT_EQ(recordBytes(record), original);
    }
    for (Attribute unsupported : {ATTRIBUTE_HEALTH, ATTRIBUTE_RESIST_FIRE, static_cast<Attribute>(-1)}) {
        EXPECT_THROW(record.baseAttribute(unsupported), Exception);
        EXPECT_THROW(record.attributeBonus(unsupported), Exception);
        EXPECT_THROW(record.setBaseAttribute(unsupported, 10), Exception);
        EXPECT_THROW(record.setAttributeBonus(unsupported, 10), Exception);
        EXPECT_EQ(recordBytes(record), original);
    }
    EXPECT_THROW(record.setArmorClassBonus(-32769), Exception);
    EXPECT_THROW(record.setArmorClassBonus(32768), Exception);
    EXPECT_THROW(record.setAgeBonus(-32769), Exception);
    EXPECT_THROW(record.setAgeBonus(32768), Exception);
    EXPECT_THROW(record.setBirthYear(static_cast<int64_t>(INT32_MIN) - 1), Exception);
    EXPECT_THROW(record.setBirthYear(static_cast<int64_t>(INT32_MAX) + 1), Exception);
    EXPECT_EQ(recordBytes(record), original);
}

UNIT_TEST(MM8CharacterSnapshot, NativeApplyClearsFormOnlyAfterAllProgressionValidationAndAliasedCaptureRefusesIt) {
    const auto native = progressionFixture();
    Character destination;
    destination.name = "Retained destination";
    destination.classType = CLASS_MM8_KNIGHT;
    destination.mm8ClassForm = mm8::ClassFormRef{"test:retained", 5};
    auto invalid = native;
    invalid.setExperience(-1);
    EXPECT_THROW(applyMM8CharacterProgression(invalid, &destination), Exception);
    EXPECT_EQ(destination.mm8ClassForm, (mm8::ClassFormRef{"test:retained", 5}));
    EXPECT_EQ(destination.name, "Retained destination");
    EXPECT_EQ(destination.classType, CLASS_MM8_KNIGHT);
    applyMM8CharacterProgression(native, &destination);
    EXPECT_FALSE(destination.mm8ClassForm);
    EXPECT_EQ(destination.classType, native.classType());
    destination.mm8ClassForm = mm8::ClassFormRef{"test:newly-attached", 1};
    auto aliased = native;
    const auto original = recordBytes(aliased);
    EXPECT_THROW(captureMM8CharacterProgression(destination, aliased, &aliased), Exception);
    EXPECT_EQ(recordBytes(aliased), original);
    EXPECT_EQ(destination.mm8ClassForm, (mm8::ClassFormRef{"test:newly-attached", 1}));
}
