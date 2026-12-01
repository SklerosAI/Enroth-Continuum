#include <array>
#include <limits>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static mm8::PortraitRules portraitRules() {
    mm8::PortraitRules result{};
    for (size_t i = 0; i < result.sexes.size(); ++i)
        result.sexes[i] = i % 2 ? SEX_FEMALE : SEX_MALE;
    for (size_t i = 0; i < result.stems.size(); ++i)
        result.stems[i] = "synthetic-face-" + std::to_string(i);
    return result;
}

static MM8PartyRecord nativeFixture() {
    // Synthetic native-shaped bytes, never a fabricated native new game or campaign-compatibility fixture.
    MM8PartyRecord record(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\xA5')));
    for (int index = 0; index < 50; ++index) {
        MM8CharacterRecord character;
        character.setName("Synthetic" + std::to_string(index));
        character.setBiography("Independent native record " + std::to_string(index));
        character.setClassType(CLASS_MM8_KNIGHT);
        character.setExperience(index * 123);
        character.setHealth(index + 1);
        character.setMana(index + 2);
        character.setBaseLevel(index + 1);
        character.setRosterReceiptBit(400 + index);
        character.setBaseAttribute(ATTRIBUTE_SPEED, 100 + index);
        character.setBaseAttribute(ATTRIBUTE_ACCURACY, 200 + index);
        character.setConditionTicks(0, 100 + index);
        character.setRecoveryTicks(60000 + index);
        character.setFace(index % 28);
        character.setVoice((index + 1) % 28); // Deliberately a different sex: native default sex follows the face.
        character.setPreviousFace((index + 2) % 28);
        character.setPreviousVoice((index + 3) % 28);
        Blob bytes;
        serialize(character, &bytes);
        std::string opaque(bytes.str());
        opaque[0x1D26] = static_cast<char>(0xA5); // Unmapped native tail must survive every composed field group.
        deserialize(Blob::fromString(std::move(opaque)), &character);
        record.replaceCharacter(index, character);
    }
    constexpr std::array<int, 5> members = {0, 49, 7, 12, 28};
    record.setActiveRosterIndexes(members);
    MM8PartyGlobals globals;
    globals.playingTimeTicks = Time::fromHours(9).ticks();
    globals.position = {123, -456, 789};
    globals.gold = 200;
    globals.food = 7;
    globals.questBits.set(512);
    globals.autonoteBits.set(300);
    replaceMM8PartyGlobals(globals, &record);
    return record;
}

UNIT_TEST(MM8PartyFieldProjection, AllFiftyRecordsAndNonadjacentOrderRoundTripWithoutPublishing) {
    const MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules());
    const Party &party = projected.party();
    EXPECT_EQ(party.pCharacters.gameTitle(), GameTitle::MM8);
    EXPECT_EQ(party.pCharacters.rosterSize(), 50);
    ASSERT_EQ(party.pCharacters.size(), 5);
    EXPECT_FALSE(party.hasActiveCharacter());
    for (int index = 0; index < 50; ++index) {
        EXPECT_EQ(party.pCharacters.rosterAt(index).name, "Synthetic" + std::to_string(index));
        EXPECT_EQ(party.pCharacters.rosterAt(index).health, index + 1);
        EXPECT_EQ(party.pCharacters.rosterAt(index).mm8RosterReceiptBit, 400 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._stats[ATTRIBUTE_SPEED], 100 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._stats[ATTRIBUTE_ACCURACY], 200 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).conditions.get(CONDITION_CURSED).ticks(), 100 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).timeToRecovery.ticks(), 60000 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uCurrentFace, index % 28);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uVoiceID, (index + 1) % 28);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uSex, index % 2 ? SEX_FEMALE : SEX_MALE);
    }
    EXPECT_EQ(party.pCharacters.rosterIdAt(1), 49);
    EXPECT_EQ(party.uCurrentYear, 1172);
    EXPECT_TRUE(party.hasAutonote(300));
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, EditsAndReorderingRetainInactiveProgressionAndOpaqueBytes) {
    const MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules());
    projected.party().pCharacters.rosterAt(49).health = 400;
    projected.party().pCharacters.rosterAt(20).mm8Biography = "Changed while inactive";
    projected.party().uNumGold = 1234;
    constexpr std::array<size_t, 3> members = {0, 7, 49};
    projected.party().pCharacters.setActiveRosterIds(members);
    MM8PartyRecord expected = original;
    auto character = expected.character(49);
    character.setHealth(400);
    expected.replaceCharacter(49, character);
    character = expected.character(20);
    character.setBiography("Changed while inactive");
    expected.replaceCharacter(20, character);
    auto globals = readMM8PartyGlobals(expected);
    globals.gold = 1234;
    replaceMM8PartyGlobals(globals, &expected);
    constexpr std::array<int, 3> nativeMembers = {0, 7, 49};
    expected.setActiveRosterIndexes(nativeMembers);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, LateRecordRefusalPreservesOriginalBackingAndCaptureDestination) {
    const MM8PartyRecord original = nativeFixture();
    for (int failingRecord : {48, 49}) { // Both a late inactive record and the last active record must be checked.
        SCOPED_TRACE(failingRecord);
        MM8PartyFieldProjection projected(original, portraitRules());
        projected.party().pCharacters.rosterAt(0).health = 1234;
        projected.party().pCharacters.rosterAt(failingRecord).experience = std::numeric_limits<uint64_t>::max();
        MM8PartyRecord destination = original;
        EXPECT_THROW(destination = projected.capture(), Exception);
        EXPECT_EQ(bytesOf(destination), bytesOf(original));
        EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
        EXPECT_EQ(projected.party().pCharacters.rosterAt(0).health, 1234);
        MM8PartyRecord invalid = original;
        auto last = invalid.character(failingRecord);
        last.setExperience(-1);
        invalid.replaceCharacter(failingRecord, last);
        const std::string before = bytesOf(invalid);
        EXPECT_THROW(MM8PartyFieldProjection(invalid, portraitRules()), Exception);
        EXPECT_EQ(bytesOf(invalid), before);
    }
}

UNIT_TEST(MM8PartyFieldProjection, EmptyOrWrongTitleStateCannotBecomeANativeCapture) {
    MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules());
    projected.party().pCharacters.setActiveRosterIds({});
    EXPECT_THROW(projected.capture(), Exception);
    projected.party().pCharacters.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(projected.capture(), Exception);
    original.setActiveRosterIndexes({});
    EXPECT_THROW(MM8PartyFieldProjection(original, portraitRules()), Exception);
}
