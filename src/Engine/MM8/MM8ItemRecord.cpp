#include "MM8ItemRecord.h"

#include <cstring>
#include <limits>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static size_t dwordOffset(MM8ItemDword field) {
    const int index = std::to_underlying(field);
    if (index < 0 || index > 5)
        throw Exception("Invalid native MM8 item dword position");
    return 4 * index;
}

static size_t byteOffset(MM8ItemByte field) {
    const int offset = std::to_underlying(field);
    if (offset < 0x18 || offset > 0x1B)
        throw Exception("Invalid native MM8 item byte position");
    return offset;
}

uint32_t MM8ItemRecord::rawDword(MM8ItemDword field) const {
    return static_cast<uint32_t>(readInteger(dwordOffset(field), 4));
}

void MM8ItemRecord::setRawDword(MM8ItemDword field, uint64_t bits) {
    const size_t offset = dwordOffset(field);
    if (bits > std::numeric_limits<uint32_t>::max())
        throw Exception("Native MM8 item dword exceeds its backing width");
    writeInteger(offset, 4, bits);
}

uint8_t MM8ItemRecord::rawByte(MM8ItemByte field) const {
    return static_cast<uint8_t>(readInteger(byteOffset(field), 1));
}

void MM8ItemRecord::setRawByte(MM8ItemByte field, uint64_t bits) {
    const size_t offset = byteOffset(field);
    if (bits > std::numeric_limits<uint8_t>::max())
        throw Exception("Native MM8 item byte exceeds its backing width");
    writeInteger(offset, 1, bits);
}

uint64_t MM8ItemRecord::expirationBits() const {
    return readInteger(0x1C, 8);
}

void MM8ItemRecord::setExpirationBits(uint64_t bits) {
    writeInteger(0x1C, 8, bits);
}

void MM8ItemRecord::reset() {
    const std::byte maximumCharges = _bytes[25];
    const std::byte padding = _bytes[27];
    _bytes.fill(std::byte{});
    _bytes[25] = maximumCharges;
    _bytes[27] = padding;
}

uint64_t MM8ItemRecord::readInteger(size_t offset, size_t width) const {
    uint64_t bits = 0;
    for (size_t i = 0; i < width; ++i)
        bits |= static_cast<uint64_t>(std::to_integer<unsigned int>(_bytes[offset + i])) << (8 * i);
    return bits;
}

void MM8ItemRecord::writeInteger(size_t offset, size_t width, uint64_t bits) {
    for (size_t i = 0; i < width; ++i)
        _bytes[offset + i] = static_cast<std::byte>((bits >> (8 * i)) & 0xFF);
}

void deserialize(const Blob &src, MM8ItemRecord *dst) {
    if (src.size() != MM8ItemRecord::byteSize)
        throw Exception("Native MM8 item record needs {} bytes, got {}", MM8ItemRecord::byteSize, src.size());
    MM8ItemRecord staged;
    std::memcpy(staged._bytes.data(), src.data(), staged._bytes.size());
    *dst = staged;
}

void serialize(const MM8ItemRecord &src, Blob *dst) {
    *dst = Blob::copy(src._bytes.data(), src._bytes.size());
}
