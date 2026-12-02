#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string recordBytes(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static MM8CharacterRecord opaqueFixture() {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 19 + 31) % 256);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    for (int slot = 0; slot < 20; ++slot)
        result.setConditionTicks(slot, 0);
    result.setFace(1);
    result.setVoice(0);
    result.setPreviousFace(29);
    result.setPreviousVoice(27);
    return result;
}

static mm8::PortraitRules syntheticPortraitRules() {
    mm8::PortraitRules result;
    for (std::string &stem : result.stems)
        stem = "synthetic-portrait";
    for (size_t i = 0; i < result.sexes.size(); ++i)
        result.sexes[i] = i % 2 ? SEX_FEMALE : SEX_MALE;
    return result;
}

UNIT_TEST(MM8CharacterStatusSnapshot, AllEighteenMappedConditionTimestampsRetainTheirNativePosition) {
    constexpr std::array<Condition, 18> conditions = {
        CONDITION_CURSED, CONDITION_WEAK, CONDITION_SLEEP, CONDITION_FEAR, CONDITION_DRUNK, CONDITION_INSANE,
        CONDITION_POISON_WEAK, CONDITION_DISEASE_WEAK, CONDITION_POISON_MEDIUM, CONDITION_DISEASE_MEDIUM,
        CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
        CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED, CONDITION_ZOMBIE,
    };
    for (size_t slot = 0; slot < conditions.size(); ++slot) {
        SCOPED_TRACE(slot);
        MM8CharacterRecord native = opaqueFixture();
        native.setConditionTicks(slot, slot == 17 ? std::numeric_limits<int64_t>::max() : (int64_t{1} << 32) + slot);
        Character character;
        character.name = "unowned identity";
        character.health = 777;
        character.conditions.set(CONDITION_GOOD, Time::fromTicks(1)); // Virtual runtime state must be cleared on apply.
        applyMM8CharacterConditions(native, &character);
        for (size_t other = 0; other < conditions.size(); ++other)
            EXPECT_EQ(character.conditions.get(conditions[other]).ticks(), native.conditionTicks(other));
        EXPECT_EQ(character.conditions.get(CONDITION_GOOD).ticks(), 0);
        EXPECT_EQ(character.name, "unowned identity");
        EXPECT_EQ(character.health, 777);
        MM8CharacterRecord captured;
        captureMM8CharacterConditions(character, native, &captured);
        EXPECT_EQ(recordBytes(captured), recordBytes(native));
        character.conditions.reset(conditions[slot]);
        MM8CharacterRecord expected = native;
        expected.setConditionTicks(slot, 0);
        captureMM8CharacterConditions(character, captured, &captured);
        EXPECT_EQ(recordBytes(captured), recordBytes(expected));
    }
}

UNIT_TEST(MM8CharacterStatusSnapshot, UnsupportedConditionsRefuseWithoutChangingRuntimeOrBacking) {
    const MM8CharacterRecord valid = opaqueFixture();
    for (int slot : {0, 17, 18, 19}) {
        MM8CharacterRecord unsupported = valid;
        unsupported.setConditionTicks(slot, slot < 18 ? -1 : 1);
        Character character;
        character.name = "unchanged";
        character.conditions.set(CONDITION_PARALYZED, Time::fromTicks(27));
        EXPECT_THROW(applyMM8CharacterConditions(unsupported, &character), Exception);
        EXPECT_EQ(character.name, "unchanged");
        EXPECT_EQ(character.conditions.get(CONDITION_PARALYZED), Time::fromTicks(27));
        EXPECT_FALSE(character.conditions.has(CONDITION_CURSED));
        MM8CharacterRecord output = valid;
        const std::string prior = recordBytes(output);
        EXPECT_THROW(captureMM8CharacterConditions(character, unsupported, &output), Exception);
        EXPECT_EQ(recordBytes(output), prior);
    }
    for (Condition condition : {CONDITION_CURSED, CONDITION_ZOMBIE, CONDITION_GOOD}) {
        Character character;
        character.conditions.set(condition, Time::fromTicks(condition == CONDITION_GOOD ? 1 : -1));
        MM8CharacterRecord output = valid;
        const std::string prior = recordBytes(output);
        EXPECT_THROW(captureMM8CharacterConditions(character, valid, &output), Exception);
        EXPECT_EQ(recordBytes(output), prior);
    }
}

UNIT_TEST(MM8CharacterStatusSnapshot, AppearanceUsesExplicitNativeFaceSexAndRetainsPromotionBackups) {
    const auto rules = syntheticPortraitRules();
    const MM8CharacterRecord native = opaqueFixture();
    Character character;
    character.name = "unowned identity";
    character.health = 345;
    character.portraitTimePassed = 99_ticks;
    character.mm8Appearance = mm8test::appearanceChoice();
    character.mm8PreviousAppearance = mm8test::appearanceChoice(true);
    applyMM8CharacterAppearance(native, rules, &character);
    EXPECT_FALSE(character.mm8Appearance);
    EXPECT_FALSE(character.mm8PreviousAppearance);
    EXPECT_EQ(character.uCurrentFace, 1);
    EXPECT_EQ(character.uVoiceID, 0);
    EXPECT_EQ(character.uPrevFace, 29);
    EXPECT_EQ(character.uPrevVoiceID, 27);
    EXPECT_EQ(character.uSex, SEX_FEMALE); // Face 1 differs from male voice 0, no global GetSexByVoice call.
    EXPECT_EQ(character.name, "unowned identity");
    EXPECT_EQ(character.health, 345);
    EXPECT_EQ(character.portraitTimePassed, 99_ticks);
    MM8CharacterRecord captured;
    captureMM8CharacterAppearance(character, native, rules, &captured);
    EXPECT_EQ(recordBytes(captured), recordBytes(native));
    character.uCurrentFace = 28;
    character.uSex = SEX_MALE; // Native GetSex returns male beyond its 28-entry face dispatch.
    MM8CharacterRecord expected = native;
    expected.setFace(28);
    captureMM8CharacterAppearance(character, captured, rules, &captured);
    EXPECT_EQ(recordBytes(captured), recordBytes(expected));
}

UNIT_TEST(MM8CharacterStatusSnapshot, AppearanceBoundsAndDerivedIdentityRejectLateWithoutPublication) {
    const auto rules = syntheticPortraitRules();
    const MM8CharacterRecord native = opaqueFixture();
    using Mutation = std::function<void(MM8CharacterRecord *)>;
    const std::array<Mutation, 4> badNative = {
        [](auto *r) { r->setFace(30); },
        [](auto *r) { r->setVoice(28); },
        [](auto *r) { r->setPreviousVoice(-1); },
        [](auto *r) { r->setPreviousFace(30); },
    };
    for (const auto &mutate : badNative) {
        MM8CharacterRecord unsupported = native;
        mutate(&unsupported);
        Character character;
        character.uCurrentFace = character.uVoiceID = character.uPrevFace = character.uPrevVoiceID = 8;
        character.uSex = SEX_MALE;
        EXPECT_THROW(applyMM8CharacterAppearance(unsupported, rules, &character), Exception);
        EXPECT_EQ(character.uCurrentFace, 8);
        EXPECT_EQ(character.uVoiceID, 8);
        EXPECT_EQ(character.uPrevFace, 8);
        EXPECT_EQ(character.uPrevVoiceID, 8);
        EXPECT_EQ(character.uSex, SEX_MALE);
    }
    using RuntimeMutation = std::function<void(Character *)>;
    const std::array<RuntimeMutation, 5> badRuntime = {
        [](auto *c) { c->uCurrentFace = 30; },
        [](auto *c) { c->uVoiceID = 28; },
        [](auto *c) { c->uPrevVoiceID = 28; },
        [](auto *c) { c->uPrevFace = INT32_MAX; },
        [](auto *c) { c->uSex = SEX_MALE; },
    };
    for (const auto &mutate : badRuntime) {
        Character character;
        applyMM8CharacterAppearance(native, rules, &character);
        mutate(&character);
        MM8CharacterRecord output;
        const std::string prior = recordBytes(output);
        EXPECT_THROW(captureMM8CharacterAppearance(character, native, rules, &output), Exception);
        EXPECT_EQ(recordBytes(output), prior);
    }
    auto brokenRules = rules;
    brokenRules.stems[29].clear();
    Character character;
    character.uCurrentFace = 8;
    EXPECT_THROW(applyMM8CharacterAppearance(native, brokenRules, &character), Exception);
    EXPECT_EQ(character.uCurrentFace, 8);
    brokenRules = rules;
    brokenRules.sexes[1] = static_cast<Sex>(99);
    EXPECT_THROW(applyMM8CharacterAppearance(native, brokenRules, &character), Exception);
    EXPECT_EQ(character.uCurrentFace, 8);
}

UNIT_TEST(MM8CharacterStatusSnapshot, RecoveryPreservesTheUnsignedWordAndChecksRuntimeRange) {
    for (uint64_t ticks : {0u, 1u, 32767u, 32768u, 65535u}) {
        MM8CharacterRecord native = opaqueFixture();
        native.setRecoveryTicks(ticks);
        Character character;
        character.health = 321;
        applyMM8CharacterRecovery(native, &character);
        EXPECT_EQ(character.timeToRecovery.ticks(), ticks);
        EXPECT_EQ(character.health, 321);
        MM8CharacterRecord captured;
        captureMM8CharacterRecovery(character, native, &captured);
        EXPECT_EQ(recordBytes(captured), recordBytes(native));
        EXPECT_EQ(std::to_integer<unsigned int>(native.bytes()[0x1BF2]), ticks & 0xFF);
        EXPECT_EQ(std::to_integer<unsigned int>(native.bytes()[0x1BF3]), ticks >> 8);
    }
    MM8CharacterRecord native = opaqueFixture();
    const std::string prior = recordBytes(native);
    EXPECT_THROW(native.setRecoveryTicks(65536), Exception);
    EXPECT_EQ(recordBytes(native), prior);
    for (int64_t ticks : {-1, 65536}) {
        Character character;
        character.timeToRecovery = Duration::fromTicks(ticks);
        MM8CharacterRecord output = native;
        EXPECT_THROW(captureMM8CharacterRecovery(character, native, &output), Exception);
        EXPECT_EQ(recordBytes(output), prior);
    }
}

UNIT_TEST(MM8CharacterStatusSnapshot, RawStatusAccessorsPreserveUnsupportedBitsAndRefuseNarrowing) {
    MM8CharacterRecord native = opaqueFixture();
    native.setConditionTicks(19, INT64_MIN);
    EXPECT_EQ(native.conditionTicks(19), INT64_MIN);
    native.setVoice(INT32_MIN);
    native.setPreviousVoice(INT32_MAX);
    native.setPreviousFace(INT32_MIN);
    EXPECT_EQ(native.voice(), INT32_MIN);
    EXPECT_EQ(native.previousVoice(), INT32_MAX);
    EXPECT_EQ(native.previousFace(), INT32_MIN);
    const std::string prior = recordBytes(native);
    for (int slot : {-1, 20}) {
        EXPECT_THROW(native.conditionTicks(slot), Exception);
        EXPECT_THROW(native.setConditionTicks(slot, 1), Exception);
    }
    EXPECT_THROW(native.setFace(-1), Exception);
    EXPECT_THROW(native.setFace(256), Exception);
    EXPECT_THROW(native.setVoice(static_cast<int64_t>(INT32_MIN) - 1), Exception);
    EXPECT_THROW(native.setPreviousVoice(static_cast<int64_t>(INT32_MAX) + 1), Exception);
    EXPECT_THROW(native.setPreviousFace(static_cast<int64_t>(INT32_MAX) + 1), Exception);
    EXPECT_EQ(recordBytes(native), prior);
}

UNIT_TEST(MM8CharacterStatusSnapshot, NativeAppearanceCaptureCannotSilentlyDropEitherCustomChoice) {
    const auto native = opaqueFixture();
    const auto rules = syntheticPortraitRules();
    for (bool previous : {false, true}) {
        Character character;
        applyMM8CharacterAppearance(native, rules, &character);
        auto &selection = previous ? character.mm8PreviousAppearance : character.mm8Appearance;
        selection = mm8test::appearanceChoice();
        auto output = native;
        EXPECT_THROW(captureMM8CharacterAppearance(character, native, rules, &output), Exception);
        EXPECT_EQ(recordBytes(output), recordBytes(native));
    }
}
