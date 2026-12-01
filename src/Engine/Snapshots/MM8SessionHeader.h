#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

class Blob;

/** Lossless native100-byte header. Text is byte-encoded by the caller, not transcoded or truncated here. */
class MM8SessionHeader {
 public:
    static constexpr size_t byteSize = 100;
    std::string_view title() const;
    std::string_view mapName() const;
    int64_t playingTimeTicks() const;

    /** At most19 bytes, no embedded NUL. Writes content+terminator only, retaining the old field tail. */
    void setTitle(std::string_view text);
    void setMapName(std::string_view text);
    void setPlayingTimeTicks(int64_t ticks);

 private:
    friend void deserialize(const Blob &src, MM8SessionHeader *dst);
    friend void serialize(const MM8SessionHeader &src, Blob *dst);
    friend MM8SessionHeader makeFreshMM8SessionHeader(std::string_view title, std::string_view map, int64_t ticks);
    void requireInitialized() const;
    std::string_view text(size_t offset) const;
    void setText(size_t offset, std::string_view value);

    std::array<uint8_t, byteSize> _bytes = {};
    bool _initialized = false;
};

/** Exact raw size only; unterminated text and arbitrary signed time still roundtrip without semantic normalization. */
void deserialize(const Blob &src, MM8SessionHeader *dst);
void serialize(const MM8SessionHeader &src, Blob *dst);

/** Explicit port-zero policy for unspecified new header bytes. Caller owns title encoding, MM8 map and Party-time agreement. */
MM8SessionHeader makeFreshMM8SessionHeader(std::string_view title, std::string_view map, int64_t ticks);
