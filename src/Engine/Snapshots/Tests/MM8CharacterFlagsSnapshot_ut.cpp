#include <array>
#include <climits>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    Blob bytes;
    serialize(record, &bytes);
    return std::string(bytes.str());
}

static MM8CharacterRecord nativeRecord(std::string bytes) {
    MM8CharacterRecord record;
    deserialize(Blob::fromString(std::move(bytes)), &record);
    return record;
}

static std::string pattern(int seed) {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t index = 0; index < bytes.size(); ++index)
        bytes[index] = static_cast<char>((index * 73 + seed * 19) & 255);
    return bytes;
}

UNIT_TEST(MM8CharacterFlagsSnapshot, ArbitraryNativePatternsRoundTripWithoutChangingOtherFields) {
    for (int seed = 0; seed < 16; ++seed) {
        SCOPED_TRACE(seed);
        const std::string wire = pattern(seed);
        const MM8CharacterRecord original = nativeRecord(wire);
        Character runtime;
        runtime.name = "Unchanged";
        runtime.health = 17;
        applyMM8CharacterFlags(original, &runtime);
        for (int id = 1; id <= 512; ++id) {
            const unsigned int mask = 0x80u >> ((id - 1) % 8);
            EXPECT_EQ(runtime._achievedAwardsBits[static_cast<AwardId>(id)],
                      !!(static_cast<unsigned char>(wire[0x3C6 + (id - 1) / 8]) & mask));
            EXPECT_EQ(runtime._characterEventBits[id],
                      !!(static_cast<unsigned char>(wire[0x1C46 + (id - 1) / 8]) & mask));
        }
        EXPECT_EQ(runtime.name, "Unchanged");
        EXPECT_EQ(runtime.health, 17);
        MM8CharacterRecord captured;
        captureMM8CharacterFlags(runtime, original, &captured);
        EXPECT_EQ(bytesOf(captured), wire);
        EXPECT_EQ(bytesOf(original), wire);
    }
}

UNIT_TEST(MM8CharacterFlagsSnapshot, NativeOneBasedBitSettersAreIsolatedAndRejectBeforeMutation) {
    const std::string original = pattern(7);
    for (bool awards : {false, true}) {
        for (int id : {1, 8, 9, 104, 105, 512}) {
            SCOPED_TRACE(id);
            MM8CharacterRecord record = nativeRecord(original);
            const size_t byte = (awards ? 0x3C6 : 0x1C46) + (id - 1) / 8;
            const unsigned int mask = 0x80u >> ((id - 1) % 8);
            const bool value = !(static_cast<unsigned char>(original[byte]) & mask);
            std::string expected = original;
            expected[byte] = static_cast<char>(static_cast<unsigned char>(expected[byte]) ^ mask);
            if (awards) {
                record.setAwardBit(id, value);
                EXPECT_EQ(record.awardBit(id), value);
            } else {
                record.setPlayerEventBit(id, value);
                EXPECT_EQ(record.playerEventBit(id), value);
            }
            EXPECT_EQ(bytesOf(record), expected);
        }
    }
    MM8CharacterRecord record = nativeRecord(original);
    for (int id : {-1, 0, 513, INT_MAX}) {
        EXPECT_THROW(record.awardBit(id), Exception);
        EXPECT_THROW(record.setAwardBit(id, true), Exception);
        EXPECT_THROW(record.playerEventBit(id), Exception);
        EXPECT_THROW(record.setPlayerEventBit(id, true), Exception);
        EXPECT_EQ(bytesOf(record), original);
    }
}

UNIT_TEST(MM8CharacterFlagsSnapshot, CapturedEditsRetainUnownedBytesAndAllowAliasedBacking) {
    MM8CharacterRecord original = nativeRecord(pattern(11));
    Character runtime;
    applyMM8CharacterFlags(original, &runtime);
    runtime._achievedAwardsBits.reset();
    runtime._characterEventBits.reset();
    for (int id : {1, 8, 9, 104, 105, 512})
        runtime._achievedAwardsBits.set(static_cast<AwardId>(id));
    runtime._characterEventBits.set(512);
    std::string expected = bytesOf(original);
    for (size_t byte = 0; byte < 64; ++byte) {
        expected[0x3C6 + byte] = 0;
        expected[0x1C46 + byte] = 0;
    }
    for (int id : {1, 8, 9, 104, 105, 512})
        expected[0x3C6 + (id - 1) / 8] |= static_cast<char>(0x80u >> ((id - 1) % 8));
    expected[0x1C46 + 63] = 1;
    captureMM8CharacterFlags(runtime, original, &original);
    EXPECT_EQ(bytesOf(original), expected);
}
