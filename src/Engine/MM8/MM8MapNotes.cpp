#include "MM8MapNotes.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "Utility/Exception.h"

namespace mm8 {
namespace {
template<class T>
T read(const std::vector<uint8_t> &bytes, size_t offset) {
    T result;
    memcpy(&result, bytes.data() + offset, sizeof(T));
    return result;
}

template<class T>
void write(std::vector<uint8_t> *bytes, size_t offset, T value) {
    memcpy(bytes->data() + offset, &value, sizeof(T));
}

// Native drawing uses the high signed32 of a 16.16 product, including floor behavior for negative positions.
int scaleCoordinate(int coordinate, int center, int zoom) {
    const int64_t product = (static_cast<int64_t>(coordinate) - center) * zoom;
    return static_cast<int>(product >= 0 ? product / 65536 : -((-product + 65535) / 65536));
}
} // namespace

MapNotes::MapNotes(std::span<const uint8_t> bytes) : _bytes(bytes.begin(), bytes.end()) {
    if (_bytes.size() != kSize)
        throw Exception("MM8 map notes require their complete native owner");
}

int32_t MapNotes::count() const {
    return read<int32_t>(_bytes, kCapacity * kRecordSize);
}

MapNote MapNotes::at(size_t index) const {
    if (index >= kCapacity)
        throw Exception("MM8 map note index is outside the native bank");
    const size_t offset = index * kRecordSize;
    const char *text = reinterpret_cast<const char *>(_bytes.data() + offset + 6);
    return {_bytes[offset] != 0, read<int16_t>(_bytes, offset + 2), read<int16_t>(_bytes, offset + 4),
        read<int16_t>(_bytes, offset + 304), std::string(text, std::find(text, text + kTextSize, '\0'))};
}

bool MapNotes::containsId(int id) const {
    // Native 0x4615C0 scans all 100 slots independently of the maintained count.
    for (size_t index = 0; index < kCapacity; ++index)
        if (_bytes[index * kRecordSize] && read<int16_t>(_bytes, index * kRecordSize + 304) == id)
            return true;
    return false;
}

bool MapNotes::validText(std::string_view text) {
    // MM8's editor at0x4CED27 sets 297 bytes, leaving one native NUL in its 298-byte field.
    return text.size() <= kTextLimit && text.find('\0') == std::string_view::npos;
}

void MapNotes::writeText(size_t index, std::string_view text) {
    const size_t offset = index * kRecordSize + 6;
    if (!text.empty())
        memcpy(_bytes.data() + offset, text.data(), text.size());
    _bytes[offset + text.size()] = 0; // Native strcpy preserves bytes after the new terminator.
}

std::optional<size_t> MapNotes::add(std::string_view text, int x, int y, std::optional<int16_t> id) {
    const int32_t oldCount = count();
    if (!validText(text) || oldCount < 0 || oldCount >= static_cast<int32_t>(kCapacity) ||
        x < std::numeric_limits<int16_t>::min() || x > std::numeric_limits<int16_t>::max() ||
        y < std::numeric_limits<int16_t>::min() || y > std::numeric_limits<int16_t>::max())
        return std::nullopt;
    for (size_t index = 0; index < kCapacity; ++index) {
        const size_t offset = index * kRecordSize;
        if (_bytes[offset])
            continue;
        // Native 0x461641 uses the first inactive record and leaves its padding and id alone.
        write(&_bytes, offset + 2, static_cast<int16_t>(x));
        write(&_bytes, offset + 4, static_cast<int16_t>(y));
        writeText(index, text);
        if (id)
            write(&_bytes, offset + 304, *id); // Authored variant0x4615EA.
        _bytes[offset] = 1;
        write(&_bytes, kCapacity * kRecordSize, oldCount + 1);
        return index;
    }
    return std::nullopt;
}

bool MapNotes::edit(size_t index, std::string_view text) {
    if (index >= kCapacity || !_bytes[index * kRecordSize] || !validText(text))
        return false;
    writeText(index, text); // Native 0x4616AA changes neither position, id nor maintained count.
    return true;
}

bool MapNotes::remove(size_t index) {
    const int32_t oldCount = count();
    if (index >= kCapacity || !_bytes[index * kRecordSize] || oldCount <= 0 || oldCount > static_cast<int32_t>(kCapacity))
        return false;
    const size_t offset = index * kRecordSize;
    // Native 0x461591 clears the record except its padding byte. Delete0x46168C decrements count separately.
    _bytes[offset] = 0;
    write(&_bytes, offset + 2, std::numeric_limits<int16_t>::max());
    write(&_bytes, offset + 4, std::numeric_limits<int16_t>::max());
    std::fill_n(_bytes.begin() + offset + 6, kTextSize, 0);
    write<int16_t>(&_bytes, offset + 304, 0);
    write(&_bytes, kCapacity * kRecordSize, oldCount - 1);
    return true;
}

int effectiveMapNoteZoom(int zoom, bool indoor) {
    if (zoom <= 0)
        throw Exception("MM8 map notes require a positive map zoom");
    if (indoor && zoom == 384)
        return 350;
    if (indoor && zoom == 768)
        return 680;
    return zoom;
}

MapNotePoint mapNoteToScreen(int x, int y, int centerX, int centerY, int zoom, bool indoor) {
    const int effective = effectiveMapNoteZoom(zoom, indoor);
    return {283 + scaleCoordinate(x, centerX, effective), 260 - scaleCoordinate(y, centerY, effective)};
}

MapNotePoint mapNoteFromScreen(int x, int y, int centerX, int centerY, int zoom, bool indoor) {
    const int effective = effectiveMapNoteZoom(zoom, indoor);
    // Native 0x4403AA truncates each floating quotient toward zero before adding/subtracting the center.
    return {centerX + static_cast<int>((static_cast<int64_t>(x) - 283) * 65536 / effective),
        centerY - static_cast<int>((static_cast<int64_t>(y) - 260) * 65536 / effective)};
}

} // namespace mm8
