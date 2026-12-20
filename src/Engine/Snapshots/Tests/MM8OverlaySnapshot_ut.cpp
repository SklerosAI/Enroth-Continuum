#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <vector>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Overlays.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8OverlaySnapshot.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytes(const MM8OverlayRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8OverlayRecord pattern() {
    std::string result(MM8OverlayRecord::byteSize, '\0');
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<char>((i * 73 + (i >> 4) + 19) & 255);
    return MM8OverlayRecord(Blob::fromString(std::move(result)));
}

static MM8OverlayRecord fixture() {
    auto result = pattern();
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        result.setWord(index, 0, 0xA500 + index);
        result.setWord(index, 2, index % 3);
        result.setWord(index, 4, 0x8000 + index);
        result.setWord(index, 6, index + 1);
        result.setWord(index, 8, 0x8000 + index);
        result.setWord(index, 10, 0x7FFF - index);
        result.setWord(index, 12, 0xFFFF - index);
        result.setWord(index, 14, 0xFF00 + index);
        result.setDamageBits(index, 0x80000000u + index);
    }
    result.setTail(0, 0x89ABCDEF);
    result.setTail(1, 0xFEDCBA98);
    return result;
}

static MM8OverlayRecord capture(const ActiveOverlayList &src, const MM8OverlayRecord &original) {
    auto result = original;
    captureMM8Overlays(src, original, MM8OverlayContext(GameTitle::MM8, 3), &result);
    return result;
}

UNIT_TEST(MM8OverlaySnapshot, RawWidthsAndPhysicalBoundariesRetainEveryByte) {
    auto record = pattern();
    const std::string before = bytes(record);
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        for (int offset = 0; offset < 16; offset += 2)
            record.setWord(index, offset, record.word(index, offset));
        record.setDamageBits(index, record.damageBits(index));
    }
    for (int index : {0, 1})
        record.setTail(index, record.tail(index));
    EXPECT_EQ(bytes(record), before);
    for (int index : {-1, 50})
        EXPECT_THROW(record.setWord(index, 0, 1), Exception);
    for (int offset : {-1, 1, 16})
        EXPECT_THROW(record.setWord(0, offset, 1), Exception);
    EXPECT_THROW(record.setWord(49, 14, 65536), Exception);
    EXPECT_THROW(record.setDamageBits(49, UINT64_MAX), Exception);
    EXPECT_THROW(record.setTail(2, 0), Exception);
    EXPECT_THROW(record.setTail(1, UINT64_MAX), Exception);
    EXPECT_EQ(bytes(record), before);
}

UNIT_TEST(MM8OverlaySnapshot, AllFiftySlotsAndOpaqueWordsRoundTripWithoutPidReinterpretation) {
    const auto original = fixture();
    ActiveOverlayList runtime;
    applyMM8Overlays(original, MM8OverlayContext(GameTitle::MM8, 3), &runtime);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(original));
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        EXPECT_EQ(runtime.pOverlays[index].pid.packed(), 0xFFFF - index);
        EXPECT_EQ(runtime.pOverlays[index].mm8OpaqueWord, 0xA500 + index);
    }
    EXPECT_EQ(runtime.mm8OpaqueTail, 0x89ABCDEF);
    EXPECT_EQ(runtime.mm8Redraw, 0xFEDCBA98);
    auto alias = original;
    captureMM8Overlays(runtime, alias, MM8OverlayContext(GameTitle::MM8, 3), &alias);
    EXPECT_EQ(bytes(alias), bytes(original));
}

UNIT_TEST(MM8OverlaySnapshot, ResetPreservesLeadingWordsAndBothTailDwords) {
    const auto original = fixture();
    ActiveOverlayList runtime;
    applyMM8Overlays(original, MM8OverlayContext(GameTitle::MM8, 3), &runtime);
    runtime.Reset();
    auto expected = original;
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        for (int offset = 2; offset < 16; offset += 2)
            expected.setWord(index, offset, 0);
        expected.setDamageBits(index, 65536);
    }
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(expected));
    auto output = original;
    captureMM8Overlays(runtime, original, MM8OverlayContext(GameTitle::MM8, 0), &output);
    EXPECT_EQ(bytes(output), bytes(expected)); // Empty catalogs are safe for entirely inactive records.
}

UNIT_TEST(MM8OverlaySnapshot, LateActiveDefinitionRefusalIsAtomicAndInactiveMetadataRemainsOpaque) {
    const auto original = fixture();
    ActiveOverlayList runtime;
    applyMM8Overlays(original, MM8OverlayContext(GameTitle::MM8, 3), &runtime);
    auto malformed = original;
    malformed.setWord(49, 2, 3);
    EXPECT_THROW(applyMM8Overlays(malformed, MM8OverlayContext(GameTitle::MM8, 3), &runtime), Exception);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(original));
    runtime.pOverlays[49].indexToOverlayTable = -1;
    auto output = pattern();
    const auto before = bytes(output);
    EXPECT_THROW(captureMM8Overlays(runtime, original, MM8OverlayContext(GameTitle::MM8, 3), &output), Exception);
    EXPECT_EQ(bytes(output), before);
    runtime.pOverlays[49].animLength = 0;
    captureMM8Overlays(runtime, original, MM8OverlayContext(GameTitle::MM8, 3), &output);
    EXPECT_EQ(output.word(49, 2), 65535);
    EXPECT_THROW(MM8OverlayContext(GameTitle::MM7, 3), Exception);
}

UNIT_TEST(MM8OverlaySnapshot, TravelVisibilityChangesOnlyControlBitAndAbsentHandleNeverWrites) {
    const auto original = fixture();
    ActiveOverlayList runtime;
    applyMM8Overlays(original, MM8OverlayContext(GameTitle::MM8, 3), &runtime);
    mm8::setTravelOverlayHidden(&runtime, 0, true);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(original));
    EXPECT_THROW(mm8::setTravelOverlayHidden(&runtime, 51, true), Exception);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(original));
    mm8::setTravelOverlayHidden(&runtime, 1, true);
    auto expected = original;
    expected.setWord(0, 14, original.word(0, 14) | 1);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(expected));
    mm8::setTravelOverlayHidden(&runtime, 50, false);
    expected.setWord(49, 14, original.word(49, 14) & ~1u);
    EXPECT_EQ(bytes(capture(runtime, original)), bytes(expected));
}

UNIT_TEST(MM8OverlaySnapshot, AdditionalCasterMetadataDoesNotExpandPhysicalOverlayHandleOwnership) {
    Party party;
    party.pCharacters.configureForTitle(GameTitle::MM8);
    const std::array<Character, 1> bodies{};
    const std::array<MM8ForkCharacterBinding, 1> bindings{{{"example:recruit", "example:knight", 1, 50}}};
    const std::array<uint8_t, 1> paid{};
    party.pCharacters = party.pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
    party.pCharacters.setActiveRosterIds(std::array<size_t, 1>{50});
    party.pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 51;
    EXPECT_NO_THROW(validateMM8PartyBuffOverlayHandles(party));
    party.pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 52;
    EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
    party.pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 51;
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 51;
    EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception); // Its overlay field still owns a real handle.
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 50;
    EXPECT_NO_THROW(validateMM8PartyBuffOverlayHandles(party));
    party.pPartyBuffs[PARTY_BUFF_FLY].overlayId = 51;
    EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
}

UNIT_TEST(MM8OverlaySnapshot, TypedBoonSourceUsesRetainedBindingWithoutExpandingPhysicalOwnership) {
    Party party;
    party.pCharacters.configureForTitle(GameTitle::MM8);
    const std::array<Character, 1> bodies{};
    const std::array<MM8ForkCharacterBinding, 1> bindings{{{"example:boon", "example:darkelf", 1, 50}}};
    party.pCharacters = party.pCharacters.withMM8AdditionalCharacters(bodies, bindings, std::array<uint8_t, 1>{0});
    SpellBuff valid;
    valid.expireTime = Time::fromHours(12);
    valid.skillMastery = MASTERY_EXPERT;
    valid.overlayId = 51;
    const std::vector<std::function<void(SpellBuff *)>> invalidShapes = {
        [](auto *b) { b->expireTime = Time(); }, [](auto *b) { b->expireTime.SetExpired(); },
        [](auto *b) { b->power = 1; }, [](auto *b) { b->skillMastery = MASTERY_NONE; },
        [](auto *b) { b->skillMastery = MASTERY_NOVICE; }, [](auto *b) { b->caster = 0; },
        [](auto *b) { b->caster = 50; }, [](auto *b) { b->overlayId = 52; }
    };
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
        auto &buff = party.pPartyBuffs[key];
        buff = valid;
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(key), MM8BuffMetadataRole::POWER);
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff), MM8BuffMetadataRole::OVERLAY);
        EXPECT_NO_THROW(validateMM8PartyBuffOverlayHandles(party));
        buff.isGM = true;
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff), MM8BuffMetadataRole::OVERLAY);
        EXPECT_NO_THROW(validateMM8PartyBuffOverlayHandles(party));
        for (const auto &change : invalidShapes) {
            buff = valid;
            change(&buff);
            EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
        }
        buff = valid;
        buff.overlayId = 0;
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff), MM8BuffMetadataRole::POWER);
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff, true), MM8BuffMetadataRole::OVERLAY);
        buff = SpellBuff();
    }
    party.pPartyBuffs[PARTY_BUFF_DETECT_LIFE] = valid;
    EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
}

UNIT_TEST(MM8OverlaySnapshot, DayProtectionAuxiliarySourcesUseRetainedBindingsAtMasterAndGrandmaster) {
    Party party;
    party.pCharacters.configureForTitle(GameTitle::MM8);
    const std::array<Character, 1> bodies{};
    const std::array<MM8ForkCharacterBinding, 1> bindings{{{"example:light", "example:priest", 1, 50}}};
    party.pCharacters = party.pCharacters.withMM8AdditionalCharacters(bodies, bindings, std::array<uint8_t, 1>{0});
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
        for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            for (bool flag : {false, true}) {
                auto &buff = party.pPartyBuffs[key];
                buff = SpellBuff();
                buff.expireTime = Time::fromHours(12);
                buff.skillMastery = mastery;
                buff.isGM = flag;
                EXPECT_EQ(mm8ExtendedBuffMetadataRole(key), MM8BuffMetadataRole::POWER);
                for (int word : {50, 51}) {
                    buff.overlayId = word;
                    EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff), MM8BuffMetadataRole::OVERLAY);
                    EXPECT_NO_THROW(validateMM8PartyBuffOverlayHandles(party));
                }
                buff.overlayId = 52;
                EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
                buff.overlayId = 0;
                EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff), MM8BuffMetadataRole::POWER);
                EXPECT_EQ(mm8ExtendedBuffMetadataRole(key, buff, true), MM8BuffMetadataRole::OVERLAY);
                buff.overlayId = 51;
                buff.power = 1;
                EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception);
                buff = SpellBuff();
            }
        }
    }
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 51;
    EXPECT_THROW(validateMM8PartyBuffOverlayHandles(party), Exception); // A bare record still denotes a physical handle.
}
