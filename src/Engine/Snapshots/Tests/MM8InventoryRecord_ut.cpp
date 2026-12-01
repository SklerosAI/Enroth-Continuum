#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string patternedBytes(size_t size, unsigned int seed) {
    std::string result(size, '\0');
    for (size_t i = 0; i < size; ++i)
        result[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 0xFF);
    return result;
}

UNIT_TEST(MM8ItemRecord, NativeResetRetainsOnlyMaximumChargesAndPadding) {
    const std::string original = patternedBytes(MM8ItemRecord::byteSize, 7);
    MM8ItemRecord record;
    deserialize(Blob::fromString(original), &record);
    const MM8ItemRecord copied = record;
    record.reset();
    std::string expected(MM8ItemRecord::byteSize, '\0');
    expected[25] = original[25];
    expected[27] = original[27];
    Blob encoded;
    serialize(record, &encoded);
    EXPECT_EQ(encoded.str(), expected);
    serialize(copied, &encoded);
    EXPECT_EQ(encoded.str(), original);
    record.reset();
    serialize(record, &encoded);
    EXPECT_EQ(encoded.str(), expected);
}

template<class Record>
static std::string bytesOf(const Record &record) {
    Blob result;
    serialize(record, &result);
    return std::string(result.str());
}

template<class Record>
static Record readRecord(std::string bytes) {
    Record result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

static void writeExpected(std::string *bytes, size_t offset, size_t width, uint64_t bits) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((bits >> (8 * i)) & 0xFF);
}

UNIT_TEST(MM8ItemRecord, ArbitraryBitsRoundTripThroughEveryRawFieldWithoutSemanticAdmission) {
    for (unsigned int seed = 0; seed < 16; ++seed) {
        const std::string original = patternedBytes(36, seed);
        auto record = readRecord<MM8ItemRecord>(original);
        EXPECT_EQ(bytesOf(record), original);
        for (int field = 0; field < 6; ++field) {
            const auto position = static_cast<MM8ItemDword>(field);
            record.setRawDword(position, record.rawDword(position));
        }
        for (int offset = 0x18; offset <= 0x1B; ++offset) {
            const auto position = static_cast<MM8ItemByte>(offset);
            record.setRawByte(position, record.rawByte(position));
        }
        record.setExpirationBits(record.expirationBits());
        EXPECT_EQ(bytesOf(record), original);
        for (size_t length : {0u, 1u, 35u, 37u}) {
            EXPECT_THROW(deserialize(Blob::fromString(std::string(length, '\0')), &record), Exception);
            EXPECT_EQ(bytesOf(record), original);
        }
    }
}

UNIT_TEST(MM8ItemRecord, ScalarBoundariesChangeOnlyTheirOwnLittleEndianBytes) {
    auto record = readRecord<MM8ItemRecord>(patternedBytes(36, 7));
    std::string expected = bytesOf(record);
    for (int field = 0; field < 6; ++field) {
        const auto position = static_cast<MM8ItemDword>(field);
        for (uint64_t bits : {uint64_t{0}, uint64_t{0x87654321}, uint64_t{UINT32_MAX}}) {
            record.setRawDword(position, bits);
            writeExpected(&expected, 4 * field, 4, bits);
            EXPECT_EQ(record.rawDword(position), bits);
            EXPECT_EQ(bytesOf(record), expected);
        }
        EXPECT_THROW(record.setRawDword(position, uint64_t{UINT32_MAX} + 1), Exception);
        EXPECT_EQ(bytesOf(record), expected);
    }
    for (int offset = 0x18; offset <= 0x1B; ++offset) {
        const auto position = static_cast<MM8ItemByte>(offset);
        for (uint64_t bits : {0u, 128u, 255u}) {
            record.setRawByte(position, bits);
            writeExpected(&expected, offset, 1, bits);
            EXPECT_EQ(record.rawByte(position), bits);
            EXPECT_EQ(bytesOf(record), expected);
        }
        EXPECT_THROW(record.setRawByte(position, 256), Exception);
        EXPECT_EQ(bytesOf(record), expected);
    }
    for (uint64_t bits : {uint64_t{0}, uint64_t{0xFEDCBA9876543210}, UINT64_MAX}) {
        record.setExpirationBits(bits);
        writeExpected(&expected, 0x1C, 8, bits);
        EXPECT_EQ(record.expirationBits(), bits);
        EXPECT_EQ(bytesOf(record), expected);
    }
    for (int field : {-1, 6, INT32_MAX}) {
        EXPECT_THROW(record.rawDword(static_cast<MM8ItemDword>(field)), Exception);
        EXPECT_THROW(record.setRawDword(static_cast<MM8ItemDword>(field), 0), Exception);
    }
    for (int offset : {-1, 0x17, 0x1C, INT32_MAX}) {
        EXPECT_THROW(record.rawByte(static_cast<MM8ItemByte>(offset)), Exception);
        EXPECT_THROW(record.setRawByte(static_cast<MM8ItemByte>(offset), 0), Exception);
    }
    EXPECT_EQ(bytesOf(record), expected);
}

UNIT_TEST(MM8InventoryRecord, EveryPhysicalItemSliceAndTheTwelveExtraRecordsStayLossless) {
    const std::string original = patternedBytes(7464, 19);
    auto character = readRecord<MM8CharacterRecord>(original);
    for (int index = 0; index < 138; ++index) {
        SCOPED_TRACE(index);
        const size_t offset = 0x4A8 + 36 * index;
        auto item = character.rawItem(index);
        EXPECT_EQ(bytesOf(item), original.substr(offset, 36));
        const std::string replacement = patternedBytes(36, index + 1);
        item = readRecord<MM8ItemRecord>(replacement);
        character.replaceRawItem(index, item);
        std::string expected = original;
        expected.replace(offset, 36, replacement);
        EXPECT_EQ(bytesOf(character), expected);
        character.replaceRawItem(index, Blob::fromString(original.substr(offset, 36)));
        EXPECT_EQ(bytesOf(character), original);
    }
    // The wire API preserves even malformed link values and all twelve records outside ordinary allocation.
    for (int cell = 0; cell < 126; ++cell)
        character.setRawInventoryCell(cell, character.rawInventoryCell(cell));
    for (int slot = 0; slot < 16; ++slot)
        character.setRawEquipmentLink(slot, character.rawEquipmentLink(slot));
    EXPECT_EQ(bytesOf(character), original);
}

UNIT_TEST(MM8InventoryRecord, GridAndEquipmentWidthsChangeOnlySelectedBackingBytes) {
    auto character = readRecord<MM8CharacterRecord>(patternedBytes(7464, 29));
    std::string expected = bytesOf(character);
    for (int cell = 0; cell < 126; ++cell) {
        for (int64_t value : {int64_t{INT32_MIN}, int64_t{-126}, int64_t{0}, int64_t{138}, int64_t{INT32_MAX}}) {
            character.setRawInventoryCell(cell, value);
            writeExpected(&expected, 0x1810 + 4 * cell, 4, static_cast<uint64_t>(value));
            EXPECT_EQ(character.rawInventoryCell(cell), value);
            EXPECT_EQ(bytesOf(character), expected);
        }
    }
    for (int slot = 0; slot < 16; ++slot) {
        for (int64_t value : {int64_t{INT32_MIN}, int64_t{-1}, int64_t{0}, int64_t{138}, int64_t{INT32_MAX}}) {
            character.setRawEquipmentLink(slot, value);
            writeExpected(&expected, 0x1C04 + 4 * slot, 4, static_cast<uint64_t>(value));
            EXPECT_EQ(character.rawEquipmentLink(slot), value);
            EXPECT_EQ(bytesOf(character), expected);
        }
    }
}

UNIT_TEST(MM8InventoryRecord, BadIndexesWidthsAndLateItemTruncationLeaveCharacterUnchanged) {
    auto character = readRecord<MM8CharacterRecord>(patternedBytes(7464, 37));
    const std::string original = bytesOf(character);
    for (int index : {-1, 138, INT32_MAX}) {
        EXPECT_THROW(character.rawItem(index), Exception);
        EXPECT_THROW(character.replaceRawItem(index, MM8ItemRecord()), Exception);
        EXPECT_THROW(character.replaceRawItem(index, Blob::fromString(std::string(36, '\0'))), Exception);
    }
    for (int cell : {-1, 126, INT32_MAX}) {
        EXPECT_THROW(character.rawInventoryCell(cell), Exception);
        EXPECT_THROW(character.setRawInventoryCell(cell, 0), Exception);
    }
    for (int slot : {-1, 16, INT32_MAX}) {
        EXPECT_THROW(character.rawEquipmentLink(slot), Exception);
        EXPECT_THROW(character.setRawEquipmentLink(slot, 0), Exception);
    }
    for (int64_t value : {int64_t{INT32_MIN} - 1, int64_t{INT32_MAX} + 1}) {
        EXPECT_THROW(character.setRawInventoryCell(125, value), Exception);
        EXPECT_THROW(character.setRawEquipmentLink(15, value), Exception);
    }
    for (size_t length : {0u, 1u, 35u, 37u}) {
        EXPECT_THROW(character.replaceRawItem(137, Blob::fromString(std::string(length, '\0'))), Exception);
        EXPECT_EQ(bytesOf(character), original);
    }
    EXPECT_EQ(bytesOf(character), original);
}
