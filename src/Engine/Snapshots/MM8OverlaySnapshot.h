#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "Engine/GameTitle.h"

class Blob;
struct ActiveOverlayList;
struct Party;

/** Exact native overlay.bin backing. No MM7 normalization of the leading words or final two DWORDs. */
class MM8OverlayRecord {
 public:
    static constexpr size_t byteSize = 1008;
    static constexpr int count = 50;
    explicit MM8OverlayRecord(const Blob &bytes);
    std::span<const std::byte, byteSize> bytes() const { return _bytes; }
    uint16_t word(int index, int offset) const;
    void setWord(int index, int offset, uint64_t bits);
    uint32_t damageBits(int index) const;
    void setDamageBits(int index, uint64_t bits);
    uint32_t tail(int index) const;
    void setTail(int index, uint64_t bits);

 private:
    std::array<std::byte, byteSize> _bytes;
};

/** Value-owned active definition boundary, supplied by the MM8 table owner. Inactive record payloads stay opaque. */
class MM8OverlayContext {
 public:
    MM8OverlayContext(GameTitle title, size_t definitions);
    size_t definitions() const { return _definitions; }
 private:
    size_t _definitions;
};

/** Direct detached projection, without allocation, Reset, rendering, PID resolution or global publication. */
void applyMM8Overlays(const MM8OverlayRecord &src, const MM8OverlayContext &context, ActiveOverlayList *dst);
void captureMM8Overlays(const ActiveOverlayList &src, const MM8OverlayRecord &original,
                       const MM8OverlayContext &context, MM8OverlayRecord *dst);

/** Audited caster metadata uses the retained roster. Other overlay fields require one of fifty physical handles. */
void validateMM8PartyBuffOverlayHandles(const Party &party);
