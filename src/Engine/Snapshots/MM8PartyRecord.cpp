#include "MM8PartyRecord.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Utility/Exception.h"

static constexpr size_t charactersOffset = 2540;
static constexpr size_t activeIndexesOffset = 375740;
static constexpr size_t activeCountOffset = 375760;
static_assert(charactersOffset + MM8PartyRecord::rosterSize * MM8CharacterRecord::byteSize == activeIndexesOffset);
static_assert(activeIndexesOffset + MM8PartyRecord::activeSlots * 4 == activeCountOffset);
static_assert(activeCountOffset + 4 <= MM8PartyRecord::byteSize);

static size_t characterOffset(int nativeRosterIndex) {
    if (nativeRosterIndex < 0 || nativeRosterIndex >= MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 roster index {} is outside the fixed 50 records", nativeRosterIndex);
    return charactersOffset + static_cast<size_t>(nativeRosterIndex) * MM8CharacterRecord::byteSize;
}

static void writeDword(std::string *bytes, size_t offset, int32_t value) {
    const uint32_t bits = static_cast<uint32_t>(value);
    for (size_t i = 0; i < 4; ++i)
        (*bytes)[offset + i] = static_cast<char>((bits >> (8 * i)) & 0xFF);
}

MM8PartyRecord::MM8PartyRecord(const Blob &bytes) {
    if (bytes.size() != byteSize)
        throw Exception("Native MM8 party record needs {} bytes, got {}", byteSize, bytes.size());
    _bytes = Blob::copy(bytes);
}

MM8PartyRecord::MM8PartyRecord(const MM8PartyRecord &other) : _bytes(Blob::share(other._bytes)) {}

MM8PartyRecord &MM8PartyRecord::operator=(const MM8PartyRecord &other) {
    if (this != &other)
        _bytes = Blob::share(other._bytes);
    return *this;
}

std::span<const std::byte, MM8PartyRecord::byteSize> MM8PartyRecord::bytes() const {
    return std::span<const std::byte, byteSize>(static_cast<const std::byte *>(_bytes.data()), byteSize);
}

MM8CharacterRecord MM8PartyRecord::character(int nativeRosterIndex) const {
    const size_t offset = characterOffset(nativeRosterIndex);
    MM8CharacterRecord result;
    deserialize(_bytes.subBlob(offset, MM8CharacterRecord::byteSize), &result);
    return result;
}

void MM8PartyRecord::replaceCharacter(int nativeRosterIndex, const MM8CharacterRecord &record) {
    replaceCharacter(nativeRosterIndex, Blob::view(record.bytes().data(), record.bytes().size()));
}

void MM8PartyRecord::replaceCharacter(int nativeRosterIndex, const Blob &bytes) {
    const size_t offset = characterOffset(nativeRosterIndex);
    if (bytes.size() != MM8CharacterRecord::byteSize)
        throw Exception("Native MM8 character replacement needs {} bytes, got {}", MM8CharacterRecord::byteSize, bytes.size());
    std::string staged(_bytes.str());
    std::memcpy(staged.data() + offset, bytes.data(), bytes.size());
    _bytes = Blob::fromString(std::move(staged));
}

std::array<int32_t, MM8PartyRecord::activeSlots> MM8PartyRecord::rawActiveRosterIndexes() const {
    std::array<int32_t, activeSlots> result;
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = readDword(activeIndexesOffset + 4 * i);
    return result;
}

int32_t MM8PartyRecord::rawActiveCount() const {
    return readDword(activeCountOffset);
}

std::vector<int> MM8PartyRecord::activeRosterIndexes() const {
    const int32_t count = rawActiveCount();
    if (count < 0 || count > activeSlots)
        throw Exception("Native MM8 active count {} has no supported mapping", count);
    const auto raw = rawActiveRosterIndexes();
    std::vector<int> result;
    result.reserve(count);
    for (int i = 0; i < activeSlots; ++i) {
        if (i >= count) {
            if (raw[i] != -1)
                throw Exception("Native MM8 unused slot {} does not contain -1", i);
        } else {
            if (raw[i] < 0 || raw[i] >= rosterSize || std::ranges::find(result, raw[i]) != result.end())
                throw Exception("Native MM8 occupied slot {} has an unsupported roster index {}", i, raw[i]);
            result.push_back(raw[i]);
        }
    }
    return result;
}

void MM8PartyRecord::setActiveRosterIndexes(std::span<const int> indexes) {
    if (indexes.size() > activeSlots)
        throw Exception("Native MM8 party has at most five occupied slots");
    std::array<int32_t, activeSlots> raw;
    raw.fill(-1);
    for (size_t i = 0; i < indexes.size(); ++i) {
        if (indexes[i] < 0 || indexes[i] >= rosterSize || std::find(raw.begin(), raw.begin() + i, indexes[i]) != raw.begin() + i)
            throw Exception("Native MM8 active mapping contains an unsupported roster index {}", indexes[i]);
        raw[i] = indexes[i];
    }
    std::string staged(_bytes.str());
    for (size_t i = 0; i < raw.size(); ++i)
        writeDword(&staged, activeIndexesOffset + 4 * i, raw[i]);
    writeDword(&staged, activeCountOffset, indexes.size());
    _bytes = Blob::fromString(std::move(staged));
}

int32_t MM8PartyRecord::readDword(size_t offset) const {
    const auto *bytes = static_cast<const unsigned char *>(_bytes.data()) + offset;
    const uint32_t value = static_cast<uint32_t>(bytes[0]) | (static_cast<uint32_t>(bytes[1]) << 8) |
        (static_cast<uint32_t>(bytes[2]) << 16) | (static_cast<uint32_t>(bytes[3]) << 24);
    return value <= 0x7FFFFFFF ? static_cast<int32_t>(value) : static_cast<int32_t>(static_cast<int64_t>(value) - 0x100000000LL);
}

void deserialize(const Blob &src, MM8PartyRecord *dst) {
    MM8PartyRecord staged(src);
    *dst = staged;
}

void serialize(const MM8PartyRecord &src, Blob *dst) {
    *dst = Blob::share(src._bytes);
}
