#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8NativeClassEvent.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"
#include "Engine/Objects/Character.h"
#include "Engine/Spells/SpellBuff.h"
#include "Utility/Exception.h"

namespace {

mm8::PortraitRules nativePortraitFixture() {
    mm8::PortraitRules result{};
    result.sexes.fill(SEX_MALE);
    for (int face : {1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 27})
        result.sexes[face] = SEX_FEMALE;
    return result;
}

Character nativeSubject() {
    Character result;
    result.classType = CLASS_MM8_KNIGHT;
    result.uCurrentFace = 5;
    result.uVoiceID = 0; // Voice disagrees with the selected face's sex.
    result.uSex = SEX_MALE; // A stale derived cache must not choose the transformation's sex either.
    result.uPrevFace = 12345;
    result.uPrevVoiceID = -12345;
    result.sResFireBase = 7;
    result.sResAirBase = 19;
    result.sResWaterBase = 20;
    result.sResEarthBase = std::bit_cast<int16_t>(uint16_t{65535});
    result.sResMindBase = 12;
    result.sResBodyBase = -123;
    result.sResSpiritBase = -456;
    result.sResPhysicalBase = 17;
    result.sResMagicBase = 18;
    result.sResLightBase = 19;
    result.sResDarkBase = 21;
    return result;
}

void expectOwnedFields(const Character &actual, const Character &expected) {
    EXPECT_EQ(actual.classType, expected.classType);
    EXPECT_EQ(actual.mm8ClassForm, expected.mm8ClassForm);
    const std::array resistance = {&Character::sResFireBase, &Character::sResAirBase, &Character::sResWaterBase,
        &Character::sResEarthBase, &Character::sResMindBase, &Character::sResBodyBase};
    for (auto member : resistance)
        EXPECT_EQ(actual.*member, expected.*member);
    EXPECT_EQ(actual.uVoiceID, expected.uVoiceID);
    EXPECT_EQ(actual.uPrevVoiceID, expected.uPrevVoiceID);
    EXPECT_EQ(actual.uPrevFace, expected.uPrevFace);
    EXPECT_EQ(actual.uCurrentFace, expected.uCurrentFace);
    EXPECT_EQ(actual.uSex, expected.uSex);
}

} // namespace

UNIT_TEST(MM8NativeClassEvent, LichSetUsesFaceAndPreservesEveryUnownedDomain) {
    auto character = nativeSubject();
    character.health = -17;
    character.mana = 103;
    character.uBirthYear = 1139;
    character.uLevel = 42;
    character.uSkillPoints = 73;
    character.experience = 7654321;
    character.name = "Independent native Set fixture";
    character._stats.fill(31);
    character._statBonuses.fill(-7);
    character.conditions.set(CONDITION_ZOMBIE, Time::fromTicks(123));
    character.pActiveSkills.fill(CombinedSkillValue(63, MASTERY_GRANDMASTER));
    character.mm8ActiveSkills.fill(CombinedSkillValue(5, MASTERY_MASTER));
    character.bHaveSpell.fill(true);
    character.mm8KnownSpells.fill(true);
    character.sResFireBonus = 7;
    character.sResMindBonus = 8;
    character.sResBodyBonus = -9;
    character.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime = Time::fromTicks(456);
    character.mm8CharacterBuffs[CHARACTER_BUFF_FIRST_MM8].power = 321;
    const Item arbitraryItem(static_cast<ItemId>(539));
    ASSERT_TRUE(character.inventory.tryRestoreAt(7, Pointi(3, 4), arbitraryItem, {arbitraryItem.itemId, Sizei(1, 1)}));
    const Character before(character);
    auto assignment = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
    EXPECT_TRUE(assignment.stillCurrent(character));
    EXPECT_FALSE(assignment.committedStillCurrent(character));
    expectOwnedFields(character, before); // Preparation is detached, even before the class byte changes.
    ASSERT_TRUE(assignment.commit(character));
    EXPECT_FALSE(assignment.stillCurrent(character));
    EXPECT_TRUE(assignment.committedStillCurrent(character));
    EXPECT_FALSE(assignment.commit(character));
    EXPECT_EQ(character.classType, CLASS_MM8_LICH);
    EXPECT_EQ(character.uCurrentFace, 27);
    EXPECT_EQ(character.uVoiceID, 27);
    EXPECT_EQ(character.uSex, SEX_FEMALE);
    EXPECT_EQ(character.uPrevFace, 5);
    EXPECT_EQ(character.uPrevVoiceID, 0);
    EXPECT_EQ(character.sResFireBase, 20);
    EXPECT_EQ(character.sResAirBase, 20);
    EXPECT_EQ(character.sResWaterBase, 20);
    EXPECT_EQ(std::bit_cast<uint16_t>(character.sResEarthBase), 65535);
    EXPECT_EQ(std::bit_cast<uint16_t>(character.sResMindBase), 65000);
    EXPECT_EQ(std::bit_cast<uint16_t>(character.sResBodyBase), 65000);
    EXPECT_EQ(character.health, before.health);
    EXPECT_EQ(character.mana, before.mana);
    EXPECT_EQ(character.uBirthYear, before.uBirthYear);
    EXPECT_EQ(character.uLevel, before.uLevel);
    EXPECT_EQ(character.uSkillPoints, before.uSkillPoints);
    EXPECT_EQ(character.experience, before.experience);
    EXPECT_EQ(character.name, before.name);
    for (auto attribute : before._stats.indices()) {
        EXPECT_EQ(character._stats[attribute], before._stats[attribute]);
        EXPECT_EQ(character._statBonuses[attribute], before._statBonuses[attribute]);
    }
    for (auto skill : before.pActiveSkills.indices())
        EXPECT_EQ(character.pActiveSkills[skill], before.pActiveSkills[skill]);
    for (auto skill : before.mm8ActiveSkills.indices())
        EXPECT_EQ(character.mm8ActiveSkills[skill], before.mm8ActiveSkills[skill]);
    for (auto spell : before.bHaveSpell.indices())
        EXPECT_EQ(character.bHaveSpell[spell], before.bHaveSpell[spell]);
    for (auto spell : before.mm8KnownSpells.indices())
        EXPECT_EQ(character.mm8KnownSpells[spell], before.mm8KnownSpells[spell]);
    EXPECT_EQ(character.conditions.get(CONDITION_ZOMBIE), Time::fromTicks(123));
    EXPECT_EQ(character.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime, Time::fromTicks(456));
    EXPECT_EQ(character.mm8CharacterBuffs[CHARACTER_BUFF_FIRST_MM8].power, 321);
    EXPECT_EQ(character.inventory.size(), 1);
    ASSERT_TRUE(character.inventory.entry(7));
    EXPECT_EQ(character.inventory.entry(7)->itemId, arbitraryItem.itemId);
    EXPECT_EQ(character.inventory.entry(7).geometry(), Recti(3, 4, 1, 1));
    const std::array untouched = {&Character::sResSpiritBase, &Character::sResPhysicalBase, &Character::sResMagicBase,
        &Character::sResLightBase, &Character::sResDarkBase, &Character::sResFireBonus, &Character::sResMindBonus, &Character::sResBodyBonus};
    for (auto member : untouched)
        EXPECT_EQ(character.*member, before.*member);
}

UNIT_TEST(MM8NativeClassEvent, UnsignedElementFloorKeepsHighWordsAndOverwritesMindBodyUnconditionally) {
    const std::array<uint16_t, 7> input = {0, 19, 20, 21, 32768, 65000, 65535};
    const std::array<uint16_t, 7> expected = {20, 20, 20, 21, 32768, 65000, 65535};
    for (size_t index = 0; index < input.size(); ++index) {
        auto character = nativeSubject();
        character.sResFireBase = character.sResAirBase = character.sResWaterBase = character.sResEarthBase =
            std::bit_cast<int16_t>(input[index]);
        character.sResMindBase = character.sResBodyBase = std::bit_cast<int16_t>(uint16_t{65535});
        auto plan = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        ASSERT_TRUE(plan.commit(character));
        for (int16_t value : {character.sResFireBase, character.sResAirBase, character.sResWaterBase, character.sResEarthBase})
            EXPECT_EQ(std::bit_cast<uint16_t>(value), expected[index]);
        EXPECT_EQ(std::bit_cast<uint16_t>(character.sResMindBase), 65000);
        EXPECT_EQ(std::bit_cast<uint16_t>(character.sResBodyBase), 65000);
    }
}

UNIT_TEST(MM8NativeClassEvent, SignedFaceHistoryFullVoiceBitsAndOutOfRangeMaleFallbackAreIndependent) {
    const std::array<uint8_t, 5> faces = {28, 29, 127, 128, 255};
    const std::array<int, 5> histories = {28, 29, 127, -128, -1};
    for (size_t index = 0; index < faces.size(); ++index) {
        auto character = nativeSubject();
        character.uCurrentFace = faces[index];
        character.uVoiceID = std::bit_cast<int32_t>(uint32_t{0xDEADBEEF});
        character.uSex = SEX_FEMALE;
        auto plan = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        ASSERT_TRUE(plan.commit(character));
        EXPECT_EQ(character.uPrevFace, histories[index]);
        EXPECT_EQ(std::bit_cast<uint32_t>(character.uPrevVoiceID), 0xDEADBEEFu);
        EXPECT_EQ(character.uCurrentFace, 26);
        EXPECT_EQ(character.uVoiceID, 26);
        EXPECT_EQ(character.uSex, SEX_MALE);
    }
    auto character = nativeSubject();
    character.uCurrentFace = 2;
    auto selected = nativePortraitFixture();
    selected.sexes[2] = SEX_FEMALE; // Consult the supplied selected table, not face parity or the current voice.
    auto plan = mm8::prepareNativeClassSetAssignment(character, 1, selected);
    ASSERT_TRUE(plan.commit(character));
    EXPECT_EQ(character.uCurrentFace, 27);
    EXPECT_EQ(character.uSex, SEX_FEMALE);
}

UNIT_TEST(MM8NativeClassEvent, EveryNativeSourceIncludingAlreadyLichRecomputesSetHistory) {
    for (int source = 0; source < 16; ++source) {
        auto character = nativeSubject();
        character.classType = *mm8::engineClass(source);
        auto first = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        ASSERT_TRUE(first.commit(character));
        EXPECT_EQ(character.uPrevFace, 5);
        EXPECT_EQ(character.uPrevVoiceID, 0);
        auto repeated = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        ASSERT_TRUE(repeated.commit(character));
        EXPECT_EQ(character.classType, CLASS_MM8_LICH);
        EXPECT_EQ(character.uPrevFace, 27);
        EXPECT_EQ(character.uPrevVoiceID, 27);
    }
}

UNIT_TEST(MM8NativeClassEvent, ChangedOwnedSourceRefusesWholeValueAndTerminalFenceChecksAllWrittenFields) {
    const std::vector<std::function<void(Character &)>> mutations = {
        [](auto &c) { ++c.sResFireBase; }, [](auto &c) { ++c.sResAirBase; }, [](auto &c) { ++c.sResWaterBase; },
        [](auto &c) { ++c.sResEarthBase; }, [](auto &c) { ++c.sResMindBase; }, [](auto &c) { ++c.sResBodyBase; },
        [](auto &c) { ++c.uVoiceID; }, [](auto &c) { ++c.uPrevVoiceID; }, [](auto &c) { ++c.uPrevFace; },
        [](auto &c) { ++c.uCurrentFace; }, [](auto &c) { c.uSex = SEX_FEMALE; },
        [](auto &c) { c.classType = CLASS_MM8_LICH; },
        [](auto &c) { c.mm8ClassForm = mm8::ClassFormRef{"test:race", 1}; },
    };
    for (const auto &mutate : mutations) {
        auto character = nativeSubject();
        auto source = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        mutate(character);
        const Character changed(character);
        EXPECT_FALSE(source.stillCurrent(character));
        EXPECT_FALSE(source.commit(character));
        EXPECT_FALSE(source.committedStillCurrent(character));
        expectOwnedFields(character, changed);
    }
    for (const auto &mutate : mutations) {
        auto character = nativeSubject();
        auto terminal = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
        ASSERT_TRUE(terminal.commit(character));
        // Apply a mutation that differs even when the terminal value already equals the source-loop fixture value.
        if (mutate.target_type() == mutations[10].target_type())
            character.uSex = SEX_MALE;
        else if (mutate.target_type() == mutations[11].target_type())
            character.classType = CLASS_MM8_KNIGHT;
        else
            mutate(character);
        EXPECT_FALSE(terminal.committedStillCurrent(character));
    }
}

UNIT_TEST(MM8NativeClassEvent, NonLichSetIsIdentityOnlyAndUnownedEditsRemainCurrent) {
    for (int target = 0; target < 16; ++target) {
        if (target == 1)
            continue;
        auto character = nativeSubject();
        auto plan = mm8::prepareNativeClassSetAssignment(character, target, nativePortraitFixture());
        character.health = 123;
        character.sResSpiritBase = -789;
        character.uPrevFace = -321;
        Character expected(character);
        expected.classType = *mm8::engineClass(target);
        ASSERT_TRUE(plan.stillCurrent(character));
        ASSERT_TRUE(plan.commit(character));
        expectOwnedFields(character, expected);
        EXPECT_EQ(character.health, 123);
        EXPECT_EQ(character.sResSpiritBase, -789);
        EXPECT_TRUE(plan.committedStillCurrent(character));
    }
    auto character = nativeSubject();
    auto lich = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
    character.health = 123;
    character.sResSpiritBase = -789;
    ASSERT_TRUE(lich.commit(character));
    EXPECT_EQ(character.health, 123);
    EXPECT_EQ(character.sResSpiritBase, -789);
}

UNIT_TEST(MM8NativeClassEvent, RefusesForeignAndRegisteredIdentityOrInvalidSelectedSexBeforeAnyWrites) {
    auto character = nativeSubject();
    const Character before(character);
    auto invalid = nativePortraitFixture();
    invalid.sexes[27] = SEX_MALE;
    EXPECT_THROW(mm8::prepareNativeClassSetAssignment(character, 1, invalid), Exception);
    expectOwnedFields(character, before);
    EXPECT_THROW(mm8::prepareNativeClassSetAssignment(character, 16, nativePortraitFixture()), Exception);
    character.classType = CLASS_KNIGHT;
    EXPECT_THROW(mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture()), Exception);
    character.classType = CLASS_MM8_LICH;
    character.mm8ClassForm = mm8::ClassFormRef{"test:custom-shadow-one", 1};
    const Character registered(character);
    EXPECT_THROW(mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture()), Exception);
    expectOwnedFields(character, registered);
}

UNIT_TEST(MM8NativeClassEvent, LichSetRetainsExactPreviousCustomChoiceAndRefusesAStaleModel) {
    auto character = nativeSubject();
    character.mm8Appearance = mm8test::appearanceChoice();
    character.mm8PreviousAppearance = mm8test::appearanceChoice(true);
    const auto original = character.mm8Appearance;
    auto stale = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
    ++character.mm8Appearance->model.version;
    EXPECT_FALSE(stale.commit(character));
    EXPECT_EQ(character.classType, CLASS_MM8_KNIGHT);
    --character.mm8Appearance->model.version;
    auto assignment = mm8::prepareNativeClassSetAssignment(character, 1, nativePortraitFixture());
    ASSERT_TRUE(assignment.commit(character));
    EXPECT_FALSE(character.mm8Appearance);
    EXPECT_EQ(character.mm8PreviousAppearance, original);
    EXPECT_EQ(character.uPrevFace, 5);
    EXPECT_EQ(character.uCurrentFace, 27);
    EXPECT_TRUE(assignment.committedStillCurrent(character));
    ++character.mm8PreviousAppearance->model.version;
    EXPECT_FALSE(assignment.committedStillCurrent(character));
}
