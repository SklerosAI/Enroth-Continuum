#include "MM8OverlaySnapshot.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

#include "Engine/Graphics/Overlays.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static size_t recordOffset(int index) {
    if (index < 0 || index >= MM8OverlayRecord::count)
        throw Exception("MM8 overlay record is outside the native fifty slots");
    return 20 * static_cast<size_t>(index);
}

static size_t wordOffset(int index, int offset) {
    if (offset < 0 || offset > 14 || offset % 2)
        throw Exception("MM8 overlay word offset is outside its physical record");
    return recordOffset(index) + offset;
}

static size_t tailOffset(int index) {
    if (index < 0 || index > 1)
        throw Exception("MM8 overlay tail is outside its two DWORDs");
    return 1000 + 4 * static_cast<size_t>(index);
}

static uint32_t readBits(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint32_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= std::to_integer<uint32_t>(bytes[offset + i]) << (8 * i);
    return result;
}

static void writeBits(std::span<std::byte> bytes, size_t offset, size_t width, uint64_t value) {
    if (value > (width == 2 ? UINT16_MAX : UINT32_MAX))
        throw Exception("MM8 overlay field exceeds its physical width");
    for (size_t i = 0; i < width; ++i)
        bytes[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 255);
}

MM8OverlayRecord::MM8OverlayRecord(const Blob &bytes) {
    if (bytes.size() != byteSize)
        throw Exception("MM8 overlay backing needs exactly1008 bytes");
    std::ranges::copy(std::span(static_cast<const std::byte *>(bytes.data()), byteSize), _bytes.begin());
}

uint16_t MM8OverlayRecord::word(int index, int offset) const { return readBits(_bytes, wordOffset(index, offset), 2); }
void MM8OverlayRecord::setWord(int index, int offset, uint64_t bits) { writeBits(_bytes, wordOffset(index, offset), 2, bits); }
uint32_t MM8OverlayRecord::damageBits(int index) const { return readBits(_bytes, recordOffset(index) + 16, 4); }
void MM8OverlayRecord::setDamageBits(int index, uint64_t bits) { writeBits(_bytes, recordOffset(index) + 16, 4, bits); }
uint32_t MM8OverlayRecord::tail(int index) const { return readBits(_bytes, tailOffset(index), 4); }
void MM8OverlayRecord::setTail(int index, uint64_t bits) { writeBits(_bytes, tailOffset(index), 4, bits); }

MM8OverlayContext::MM8OverlayContext(GameTitle title, size_t definitions) : _definitions(definitions) {
    if (title != GameTitle::MM8 || definitions > 32768)
        throw Exception("Native overlay definitions need an explicit MM8 signed-word catalog");
}

static void validate(const ActiveOverlayList &overlays, const MM8OverlayContext &context) {
    for (const ActiveOverlay &record : overlays.pOverlays)
        if (record.animLength > 0 && (record.indexToOverlayTable < 0 ||
            static_cast<size_t>(record.indexToOverlayTable) >= context.definitions()))
            throw Exception("Active MM8 overlay has no explicit definition binding");
}

void applyMM8Overlays(const MM8OverlayRecord &src, const MM8OverlayContext &context, ActiveOverlayList *dst) {
    ActiveOverlayList staged = *dst;
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        ActiveOverlay &record = staged.pOverlays[index];
        record.mm8OpaqueWord = src.word(index, 0);
        record.indexToOverlayTable = std::bit_cast<int16_t>(src.word(index, 2));
        record.spriteFrameTime = std::bit_cast<int16_t>(src.word(index, 4));
        record.animLength = std::bit_cast<int16_t>(src.word(index, 6));
        record.screenSpaceX = std::bit_cast<int16_t>(src.word(index, 8));
        record.screenSpaceY = std::bit_cast<int16_t>(src.word(index, 10));
        record.pid = Pid::fromPacked(src.word(index, 12)); // Raw target metadata, not an MM8 character source.
        record.projSize = std::bit_cast<int16_t>(src.word(index, 14));
        record.fpDamageMod = std::bit_cast<int32_t>(src.damageBits(index));
    }
    staged.mm8OpaqueTail = src.tail(0);
    staged.mm8Redraw = src.tail(1);
    validate(staged, context);
    static_assert(std::is_nothrow_move_assignable_v<ActiveOverlayList>);
    *dst = std::move(staged);
}

void captureMM8Overlays(const ActiveOverlayList &src, const MM8OverlayRecord &original,
                       const MM8OverlayContext &context, MM8OverlayRecord *dst) {
    validate(src, context);
    MM8OverlayRecord staged = original;
    for (int index = 0; index < MM8OverlayRecord::count; ++index) {
        const ActiveOverlay &record = src.pOverlays[index];
        staged.setWord(index, 0, record.mm8OpaqueWord);
        staged.setWord(index, 2, static_cast<uint16_t>(record.indexToOverlayTable));
        staged.setWord(index, 4, static_cast<uint16_t>(record.spriteFrameTime));
        staged.setWord(index, 6, static_cast<uint16_t>(record.animLength));
        staged.setWord(index, 8, static_cast<uint16_t>(record.screenSpaceX));
        staged.setWord(index, 10, static_cast<uint16_t>(record.screenSpaceY));
        staged.setWord(index, 12, record.pid.packed());
        staged.setWord(index, 14, static_cast<uint16_t>(record.projSize));
        staged.setDamageBits(index, static_cast<uint32_t>(record.fpDamageMod));
    }
    staged.setTail(0, src.mm8OpaqueTail);
    staged.setTail(1, src.mm8Redraw);
    *dst = std::move(staged);
}

void validateMM8PartyBuffOverlayHandles(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("Native party overlay references need an MM8 Party");
    for (PartyBuff key : party.pPartyBuffs.indices()) {
        const SpellBuff &buff = party.pPartyBuffs[key];
        if (mm8ExtendedBuffMetadataRole(key, buff) == MM8BuffMetadataRole::OVERLAY) {
            // Ordinary casts store a one-based retained character source here, not a physical overlay handle.
            if (buff.overlayId < 0 || static_cast<size_t>(buff.overlayId) > party.pCharacters.rosterSize())
                throw Exception("MM8 party buff references an absent retained character");
            if (buff.overlayId != 0)
                (void)party.pCharacters.mm8BindingForRoster(buff.overlayId - 1);
        } else {
            mm8::validateOverlayHandle(buff.overlayId);
        }
    }
}
