#include "MM8SessionHeader.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <string>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

void MM8SessionHeader::requireInitialized() const {
    if (!_initialized)
        throw Exception("MM8 session header has no original or explicit fresh backing");
}

std::string_view MM8SessionHeader::text(size_t offset) const {
    requireInitialized();
    const auto begin = _bytes.begin() + offset;
    const auto end = std::find(begin, begin + 20, 0);
    if (end == begin + 20)
        throw Exception("Native MM8 session header text is not terminated");
    return std::string_view(reinterpret_cast<const char *>(_bytes.data() + offset), end - begin);
}

void MM8SessionHeader::setText(size_t offset, std::string_view value) {
    requireInitialized();
    if (value.size() > 19 || value.find('\0') != std::string_view::npos)
        throw Exception("MM8 session header text needs at most19 bytes without embedded NUL");
    if (!value.empty())
        std::memmove(_bytes.data() + offset, value.data(), value.size());
    _bytes[offset + value.size()] = 0;
}

std::string_view MM8SessionHeader::title() const { return text(0); }
std::string_view MM8SessionHeader::mapName() const { return text(20); }
void MM8SessionHeader::setTitle(std::string_view value) { setText(0, value); }
void MM8SessionHeader::setMapName(std::string_view value) { setText(20, value); }

int64_t MM8SessionHeader::playingTimeTicks() const {
    requireInitialized();
    uint64_t bits = 0;
    for (size_t i = 0; i < 8; i++)
        bits |= static_cast<uint64_t>(_bytes[40 + i]) << (8 * i);
    return std::bit_cast<int64_t>(bits);
}

void MM8SessionHeader::setPlayingTimeTicks(int64_t ticks) {
    requireInitialized();
    const uint64_t bits = static_cast<uint64_t>(ticks);
    for (size_t i = 0; i < 8; i++)
        _bytes[40 + i] = static_cast<uint8_t>(bits >> (8 * i));
}

void deserialize(const Blob &src, MM8SessionHeader *dst) {
    if (src.size() != MM8SessionHeader::byteSize)
        throw Exception("Native MM8 session header needs exactly100 bytes");
    MM8SessionHeader staged;
    std::memcpy(staged._bytes.data(), src.data(), staged._bytes.size());
    staged._initialized = true;
    *dst = staged;
}

void serialize(const MM8SessionHeader &src, Blob *dst) {
    src.requireInitialized();
    *dst = Blob::fromString(std::string(reinterpret_cast<const char *>(src._bytes.data()), src._bytes.size()));
}

MM8SessionHeader makeFreshMM8SessionHeader(std::string_view title, std::string_view map, int64_t ticks) {
    MM8SessionHeader result;
    result._initialized = true; // Explicit fresh container payload policy; imported reserved bytes are never zeroed.
    result.setTitle(title);
    result.setMapName(map);
    result.setPlayingTimeTicks(ticks);
    return result;
}
