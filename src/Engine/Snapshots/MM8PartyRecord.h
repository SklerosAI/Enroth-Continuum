#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Utility/Memory/Blob.h"

#include "MM8CharacterRecord.h"

/**
 * Exact native MM8 party backing with audited roster slices and active-index metadata. Construction requires
 * original bytes. Unknown state is never initialized or inferred from MM7/runtime structures.
 * Copies share immutable backing until an explicit replacement. No session save/load admission is provided.
 */
class MM8PartyRecord {
 public:
    static constexpr size_t byteSize = 598132;
    static constexpr int rosterSize = 50;
    static constexpr int activeSlots = 5;

    explicit MM8PartyRecord(const Blob &bytes);
    MM8PartyRecord(const MM8PartyRecord &other);
    MM8PartyRecord &operator=(const MM8PartyRecord &other);

    std::span<const std::byte, byteSize> bytes() const;
    MM8CharacterRecord character(int nativeRosterIndex) const;
    void replaceCharacter(int nativeRosterIndex, const MM8CharacterRecord &record);
    void replaceCharacter(int nativeRosterIndex, const Blob &bytes);

    /** Raw inspection never validates, compacts or normalizes imported index/count bytes. */
    std::array<int32_t, activeSlots> rawActiveRosterIndexes() const;
    int32_t rawActiveCount() const;

    /** Checks compact occupied order, native bounds, uniqueness, count agreement and -1 in every unused slot. */
    std::vector<int> activeRosterIndexes() const;

    /** Validates the complete mapping before atomically changing only the five indexes and count. Empty is allowed. */
    void setActiveRosterIndexes(std::span<const int> indexes);

 private:
    friend void deserialize(const Blob &src, MM8PartyRecord *dst);
    friend void serialize(const MM8PartyRecord &src, Blob *dst);
    int32_t readDword(size_t offset) const;

 private:
    Blob _bytes;
};

/** Exact-size raw decode, without semantic admission. A failure leaves the previous backing unchanged. */
void deserialize(const Blob &src, MM8PartyRecord *dst);
void serialize(const MM8PartyRecord &src, Blob *dst);
