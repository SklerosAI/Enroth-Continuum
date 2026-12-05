#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

class Blob;

/** Native dword positions; their signed interpretation and item semantics require explicit MM8 context. */
enum class MM8ItemDword {
    NUMBER = 0, ENCHANTMENT = 1, ENCHANTMENT_STRENGTH = 2, SPECIAL_ENCHANTMENT = 3, CHARGES = 4, FLAGS = 5
};

enum class MM8ItemByte {
    BODY_SLOT = 0x18, MAX_CHARGES = 0x19, OWNER = 0x1A, PADDING = 0x1B
};

/**
 * Lossless native MM8 item backing, independent of runtime Item and global title dispatch.
 * Accessors expose raw bit patterns, not validated item IDs, enchantments, ownership or timestamps.
 * The padding byte at 0x1B is raw storage; every unrelated field survives mutation. This grants no inventory/save admission.
 */
class MM8ItemRecord {
 public:
    static constexpr size_t byteSize = 36;
    bool operator==(const MM8ItemRecord &) const = default;

    std::span<const std::byte, byteSize> bytes() const { return _bytes; }
    uint32_t rawDword(MM8ItemDword field) const;
    void setRawDword(MM8ItemDword field, uint64_t bits);
    uint8_t rawByte(MM8ItemByte field) const;
    void setRawByte(MM8ItemByte field, uint64_t bits);
    uint64_t expirationBits() const;
    void setExpirationBits(uint64_t bits);

    /** Native reset clears the item but retains maximum charges and padding (bytes 25 and 27). */
    void reset();

 private:
    friend void deserialize(const Blob &src, MM8ItemRecord *dst);
    friend void serialize(const MM8ItemRecord &src, Blob *dst);
    uint64_t readInteger(size_t offset, size_t width) const;
    void writeInteger(size_t offset, size_t width, uint64_t bits);
    std::array<std::byte, byteSize> _bytes{};
};
static_assert(sizeof(MM8ItemRecord) == MM8ItemRecord::byteSize);

/** Exact-size raw decode; malformed lengths leave dst unchanged. No field is interpreted or normalized. */
void deserialize(const Blob &src, MM8ItemRecord *dst);
void serialize(const MM8ItemRecord &src, Blob *dst);
