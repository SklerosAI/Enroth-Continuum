#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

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

static std::string arbitraryBytes() {
    std::string result(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<char>((17 * i + 11) % 256);
    return result;
}

UNIT_TEST(MM8CharacterRecord, RawRoundTripPreservesEveryByteWithoutSemanticAdmission) {
    const std::string original = arbitraryBytes();
    MM8CharacterRecord record = readRecord(original);
    EXPECT_EQ(record.bytes().size(), 7464);
    EXPECT_EQ(recordBytes(record), original);
    EXPECT_THROW(record.validateKnownFields(), Exception);
    EXPECT_EQ(recordBytes(record), original); // Even invalid typed fields remain raw, lossless data.
    for (size_t length : {0u, 1u, 7463u, 7465u}) {
        SCOPED_TRACE(length);
        EXPECT_THROW(deserialize(Blob::fromString(std::string(length, '\0')), &record), Exception);
        EXPECT_EQ(recordBytes(record), original);
    }
}

UNIT_TEST(MM8CharacterRecord, TextBoundsAndShortRewritesPreserveFullBiographyBacking) {
    const std::string original = arbitraryBytes();
    MM8CharacterRecord record = readRecord(original);
    const std::string name(31, 'n');
    const std::string biography(649, 'b');
    record.setName(name);
    record.setBiography(biography);
    EXPECT_EQ(record.name(), name);
    EXPECT_EQ(record.biography(), biography);
    std::string expected = original;
    expected.replace(0xA8, 32, name + '\0');
    expected.replace(0xC8, 650, biography + '\0');
    EXPECT_EQ(recordBytes(record), expected);

    // A short explicit rewrite changes only the new prefix and terminator, preserving the rest of the 650 bytes.
    record.setBiography("short");
    expected.replace(0xC8, 6, std::string("short\0", 6));
    EXPECT_EQ(record.biography(), "short");
    EXPECT_EQ(recordBytes(record), expected);
    record.setName(record.name().substr(1)); // Aliasing a getter's view must not invoke overlapping memcpy.
    expected.replace(0xA8, 31, std::string(30, 'n') + '\0');
    EXPECT_EQ(recordBytes(record), expected);
    EXPECT_THROW(record.setName(std::string(32, 'x')), Exception);
    EXPECT_THROW(record.setBiography(std::string(650, 'x')), Exception);
    EXPECT_THROW(record.setName(std::string_view("a\0b", 3)), Exception);
    EXPECT_THROW(record.setBiography(std::string_view("a\0b", 3)), Exception);
    EXPECT_EQ(recordBytes(record), expected);

    std::string unterminated = expected;
    unterminated.replace(0xA8, 32, std::string(32, 'x'));
    unterminated.replace(0xC8, 650, std::string(650, 'y'));
    record = readRecord(unterminated);
    EXPECT_THROW(record.name(), Exception);
    EXPECT_THROW(record.biography(), Exception);
    EXPECT_EQ(recordBytes(record), unterminated);
}

UNIT_TEST(MM8CharacterRecord, TextTailOwnershipRequiresEqualPrefixesAndPreservesEveryOtherByte) {
    auto source = readRecord(arbitraryBytes());
    source.setName(std::string(31, 'n'));
    source.setBiography(std::string(649, 'b'));
    source.setName("N");
    source.setBiography("");
    MM8CharacterRecord projected;
    projected.setName("N");
    std::string expected = recordBytes(projected);
    const auto original = recordBytes(source);
    expected.replace(0xAA, 30, original.substr(0xAA, 30));
    expected.replace(0xC9, 649, original.substr(0xC9, 649));
    projected.retainTextTails(source);
    EXPECT_EQ(recordBytes(projected), expected);
    projected.retainTextTails(projected);
    EXPECT_EQ(recordBytes(projected), expected);

    auto different = source;
    different.setName("other");
    EXPECT_THROW(projected.retainTextTails(different), Exception);
    EXPECT_EQ(recordBytes(projected), expected);
    auto malformed = original;
    malformed.replace(0xC8, 650, std::string(650, 'x'));
    const auto invalid = readRecord(std::move(malformed));
    EXPECT_THROW(projected.retainTextTails(invalid), Exception);
    EXPECT_EQ(recordBytes(projected), expected); // Valid first-field tails must not publish before second-field refusal.

    source.setName(std::string(31, 'n'));
    source.setBiography(std::string(649, 'b'));
    projected.setName(source.name());
    projected.setBiography(source.biography());
    const auto full = recordBytes(projected);
    projected.retainTextTails(source);
    EXPECT_EQ(recordBytes(projected), full); // Maximal prefixes leave no tail to copy.
}

UNIT_TEST(MM8CharacterRecord, AllNativeClassesAndSkillsUseExplicitMappings) {
    MM8CharacterRecord record = readRecord(arbitraryBytes());
    std::string expected = recordBytes(record);
    for (int native = 0; native < 16; ++native) {
        SCOPED_TRACE(native);
        const Class classType = *mm8::engineClass(native);
        record.setClassType(classType);
        expected[0x352] = native;
        EXPECT_EQ(record.classType(), classType);
        EXPECT_EQ(recordBytes(record), expected);
    }
    const std::array<CombinedSkillValue, 5> values = {
        CombinedSkillValue::none(), CombinedSkillValue(1, MASTERY_NOVICE), CombinedSkillValue(7, MASTERY_EXPERT),
        CombinedSkillValue(13, MASTERY_MASTER), CombinedSkillValue(63, MASTERY_GRANDMASTER),
    };
    for (int native = 0; native < 39; ++native) {
        SCOPED_TRACE(native);
        const Skill skill = *mm8::engineSkill(native);
        for (CombinedSkillValue value : values) {
            record.setSkill(skill, value);
            expected[0x378 + 2 * native] = value.joined() & 0xFF;
            expected[0x378 + 2 * native + 1] = value.joined() >> 8;
            EXPECT_EQ(record.skill(skill), value);
            EXPECT_EQ(recordBytes(record), expected);
        }
    }
    EXPECT_THROW(record.setClassType(CLASS_KNIGHT), Exception);
    EXPECT_THROW(record.skill(SKILL_DIPLOMACY), Exception);
    EXPECT_THROW(record.setSkill(SKILL_DIPLOMACY, CombinedSkillValue::novice()), Exception);
    EXPECT_THROW(record.setSkill(SKILL_SWORD, CombinedSkillValue(1, static_cast<Mastery>(99))), Exception);
    EXPECT_EQ(recordBytes(record), expected);
}

UNIT_TEST(MM8CharacterRecord, AllSpellSlotsTranslateOrRefuseWithoutNormalizingRawBytes) {
    MM8CharacterRecord empty;
    empty.setName("hero");
    empty.setBiography("biography");
    const std::string blank = recordBytes(empty);
    for (int native = 1; native <= 132; ++native) {
        SCOPED_TRACE(native);
        std::string raw = blank;
        raw[0x406 + native - 1] = 1;
        raw[0x1C45] = native;
        MM8CharacterRecord record = readRecord(raw);
        const auto spell = mm8::engineSpell(native);
        if (spell) {
            EXPECT_TRUE(record.knowsSpell(*spell));
            EXPECT_EQ(record.quickSpell(), *spell);
            EXPECT_NO_THROW(record.validateKnownFields());
            record.setSpellKnown(*spell, false);
            raw[0x406 + native - 1] = 0;
            EXPECT_EQ(recordBytes(record), raw);
            record.setQuickSpell(*spell);
            EXPECT_EQ(recordBytes(record), raw);
        } else {
            EXPECT_THROW(record.quickSpell(), Exception);
            EXPECT_THROW(record.validateKnownFields(), Exception);
            EXPECT_EQ(recordBytes(record), raw);
        }
    }
    EXPECT_THROW(empty.knowsSpell(SPELL_LIGHT_SUMMON_ELEMENTAL), Exception);
    EXPECT_THROW(empty.setSpellKnown(SPELL_LIGHT_SUMMON_ELEMENTAL, true), Exception);
    EXPECT_THROW(empty.setQuickSpell(SPELL_DRAGON_RANGED_ATTACK), Exception);
    EXPECT_THROW(empty.setQuickSpell(SPELL_MM8_CANNONBALL), Exception);
    EXPECT_THROW(empty.setSpellKnown(SPELL_MM8_CANNONBALL, true), Exception);
    EXPECT_EQ(recordBytes(empty), blank);
}

UNIT_TEST(MM8CharacterRecord, PageQuickSpellAndSignedReceiptMutationsStayWithinTheirFields) {
    MM8CharacterRecord record = readRecord(arbitraryBytes());
    std::string expected = recordBytes(record);
    for (int page = 0; page < 12; ++page) {
        record.setSpellbookPage(page);
        expected[0x1C44] = page;
        EXPECT_EQ(record.spellbookPage(), page);
        EXPECT_EQ(recordBytes(record), expected);
    }
    for (int bit : {-32768, -1, 0, 400, 449, 32767}) {
        SCOPED_TRACE(bit);
        record.setRosterReceiptBit(bit);
        expected[0x1BF0] = static_cast<unsigned int>(bit) & 0xFF;
        expected[0x1BF1] = (static_cast<unsigned int>(bit) >> 8) & 0xFF;
        EXPECT_EQ(record.rosterReceiptBit(), bit);
        EXPECT_EQ(recordBytes(record), expected);
    }
    record.setQuickSpell(SPELL_NONE);
    expected[0x1C45] = 0;
    EXPECT_EQ(record.quickSpell(), SPELL_NONE);
    EXPECT_EQ(recordBytes(record), expected);
    EXPECT_THROW(record.setSpellbookPage(-1), Exception);
    EXPECT_THROW(record.setSpellbookPage(12), Exception);
    EXPECT_THROW(record.setRosterReceiptBit(-32769), Exception);
    EXPECT_THROW(record.setRosterReceiptBit(32768), Exception);
    EXPECT_EQ(recordBytes(record), expected);
}

UNIT_TEST(MM8CharacterRecord, InvalidKnownEncodingsRefuseTypedAccessWithoutChangingBacking) {
    MM8CharacterRecord empty;
    const std::string blank = recordBytes(empty);
    using Mutation = std::function<void(std::string *)>;
    const std::array<Mutation, 7> mutations = {
        [](auto *v) { (*v)[0x352] = 16; },
        [](auto *v) { (*v)[0x378] = 0x40; }, // Mastery without level must not reach the asserting constructor.
        [](auto *v) { (*v)[0x378] = 1; (*v)[0x379] = static_cast<char>(0x80); }, // Unknown high bits.
        [](auto *v) { (*v)[0x378] = static_cast<char>(0xC1); }, // Conflicting mastery bits, not a canonical learned skill.
        [](auto *v) { (*v)[0x406] = 2; },
        [](auto *v) { (*v)[0x1C44] = 12; },
        [](auto *v) { (*v)[0x1C45] = static_cast<char>(255); },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        std::string raw = blank;
        mutations[i](&raw);
        MM8CharacterRecord record = readRecord(raw);
        EXPECT_THROW(record.validateKnownFields(), Exception);
        EXPECT_EQ(recordBytes(record), raw);
    }
}

static void setExpectedInteger(std::string *bytes, size_t offset, size_t width, uint64_t bits) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((bits >> (8 * i)) & 0xFF);
}

UNIT_TEST(MM8CharacterRecord, SignedExperiencePreservesAllEightBytesAndEveryOtherField) {
    MM8CharacterRecord record = readRecord(arbitraryBytes());
    std::string expected = recordBytes(record);
    const std::array<int64_t, 6> values = {
        std::numeric_limits<int64_t>::min(), -1, 0, 1, 0x100000001LL, std::numeric_limits<int64_t>::max(),
    };
    for (int64_t value : values) {
        SCOPED_TRACE(value);
        record.setExperience(value);
        setExpectedInteger(&expected, 0xA0, 8, static_cast<uint64_t>(value));
        EXPECT_EQ(record.experience(), value);
        EXPECT_EQ(recordBytes(record), expected);
        EXPECT_EQ(readRecord(expected).experience(), value);
    }
}

UNIT_TEST(MM8CharacterRecord, SignedHealthManaAndLevelsCheckRepresentationBeforeMutation) {
    struct Scalar {
        size_t offset;
        size_t width;
        int64_t minimum;
        int64_t maximum;
        std::function<int64_t(const MM8CharacterRecord &)> read;
        std::function<void(MM8CharacterRecord *, int64_t)> write;
    };
    const std::array<Scalar, 4> fields = {{
        {0x1BF8, 4, INT32_MIN, INT32_MAX, &MM8CharacterRecord::health, &MM8CharacterRecord::setHealth},
        {0x1BFC, 4, INT32_MIN, INT32_MAX, &MM8CharacterRecord::mana, &MM8CharacterRecord::setMana},
        {0x372, 2, INT16_MIN, INT16_MAX, &MM8CharacterRecord::baseLevel, &MM8CharacterRecord::setBaseLevel},
        {0x374, 2, INT16_MIN, INT16_MAX, &MM8CharacterRecord::levelBonus, &MM8CharacterRecord::setLevelBonus},
    }};
    MM8CharacterRecord record = readRecord(arbitraryBytes());
    std::string expected = recordBytes(record);
    for (const Scalar &field : fields) {
        SCOPED_TRACE(field.offset);
        for (int64_t value : {field.minimum, int64_t{-1}, int64_t{0}, int64_t{1}, field.maximum}) {
            field.write(&record, value);
            setExpectedInteger(&expected, field.offset, field.width, static_cast<uint64_t>(value));
            EXPECT_EQ(field.read(record), value);
            EXPECT_EQ(recordBytes(record), expected);
            EXPECT_EQ(field.read(readRecord(expected)), value);
        }
        EXPECT_THROW(field.write(&record, field.minimum - 1), Exception);
        EXPECT_THROW(field.write(&record, field.maximum + 1), Exception);
        EXPECT_EQ(recordBytes(record), expected);
    }
}

UNIT_TEST(MM8CharacterRecord, SkillPointsUseTheCorroboratedUnsignedDwordRange) {
    MM8CharacterRecord record = readRecord(arbitraryBytes());
    std::string expected = recordBytes(record);
    const std::array<uint64_t, 5> values = {0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF};
    for (uint64_t value : values) {
        record.setSkillPoints(value);
        setExpectedInteger(&expected, 0x1BF4, 4, value);
        EXPECT_EQ(record.skillPoints(), value);
        EXPECT_EQ(recordBytes(record), expected);
        EXPECT_EQ(readRecord(expected).skillPoints(), value);
    }
    EXPECT_THROW(record.setSkillPoints(uint64_t{1} << 32), Exception);
    EXPECT_THROW(record.setSkillPoints(std::numeric_limits<uint64_t>::max()), Exception);
    EXPECT_EQ(recordBytes(record), expected);
}
