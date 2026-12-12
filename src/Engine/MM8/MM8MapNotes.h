#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm8 {

struct MapNote {
    bool active = false;
    int16_t x = 0;
    int16_t y = 0;
    int16_t id = 0;
    std::string text;
};

struct MapNotePoint {
    int x = 0;
    int y = 0;
    bool operator==(const MapNotePoint &) const = default;
};

/** Typed edits over the existing native map owner. Reading never normalizes padding, inactive records or count. */
class MapNotes {
 public:
    static constexpr size_t kCapacity = 100;
    static constexpr size_t kRecordSize = 306;
    static constexpr size_t kTextSize = 298;
    static constexpr size_t kTextLimit = kTextSize - 1;
    static constexpr size_t kSize = kCapacity * kRecordSize + sizeof(int32_t);

    explicit MapNotes(std::span<const uint8_t> bytes);
    const std::vector<uint8_t> &bytes() const { return _bytes; }
    int32_t count() const;
    MapNote at(size_t index) const;
    bool containsId(int id) const;

    /** Native user insertion preserves the chosen inactive slot's id. Authored insertion explicitly supplies one. */
    std::optional<size_t> add(std::string_view text, int x, int y, std::optional<int16_t> id = std::nullopt);
    bool edit(size_t index, std::string_view text);
    bool remove(size_t index);

 private:
    static bool validText(std::string_view text);
    void writeText(size_t index, std::string_view text);
    std::vector<uint8_t> _bytes;
};

/** MM8's native indoor map scale corrections. Outdoor scales and the shared saved zoom remain unchanged. */
int effectiveMapNoteZoom(int zoom, bool indoor);
MapNotePoint mapNoteToScreen(int x, int y, int centerX, int centerY, int zoom, bool indoor);
MapNotePoint mapNoteFromScreen(int x, int y, int centerX, int centerY, int zoom, bool indoor);

} // namespace mm8
