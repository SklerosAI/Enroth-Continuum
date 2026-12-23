#include "MM8MapFixes.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Objects/Decoration.h"

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Memory/Blob.h"
#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

static constexpr uint32_t kOwnFaceExtra = 0x80000000; // Set on exactly the faces of these maps that have a face extra of their own.
static constexpr uint32_t kChestFace = std::to_underlying(FACE_CLICKABLE) | kOwnFaceExtra;

static uint32_t readUnsigned(std::string_view bytes, size_t offset, int size) {
    uint32_t result = 0;
    for (int i = 0; i < size; ++i)
        result |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
    return result;
}

static void writeUnsigned(std::string *bytes, size_t offset, int size, uint32_t value) {
    for (int i = 0; i < size; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 255);
}

static void replaceUnsigned(std::string *bytes, size_t offset, int size, uint32_t from, uint32_t to) {
    assert(readUnsigned(*bytes, offset, size) == from);
    writeUnsigned(bytes, offset, size, to);
}

static void setFaceFlags(std::string *bytes, size_t offset, uint32_t flags, bool on) {
    const uint32_t attributes = readUnsigned(*bytes, offset, 4);
    assert(((attributes & std::to_underlying(FACE_CLICKABLE)) != 0) != on);
    writeUnsigned(bytes, offset, 4, on ? attributes | flags : attributes & ~flags);
}

/**
 * Layout of a BLV, as `deserialize()` reads an `IndoorLocation_MM8`: a 136-byte header, counted 6-byte vertices,
 * counted 96-byte faces, face data, 10-byte face texture names, counted 36-byte face extras and their 10-byte texture
 * names, counted 120-byte sectors, sector data, sector light data, a door count, then counted 32-byte decorations.
 */
class MapFixBlvLayout {
 public:
    explicit MapFixBlvLayout(std::string_view bytes) {
        const size_t faceCountOffset = 136 + 4 + readUnsigned(bytes, 136, 4) * 6;
        _faces = faceCountOffset + 4;
        _extraCountOffset = _faces + readUnsigned(bytes, faceCountOffset, 4) * (96 + 10) + readUnsigned(bytes, 104, 4); // Header's face data size.
        _extras = _extraCountOffset + 4;
        const size_t sectorCountOffset = _extras + readUnsigned(bytes, _extraCountOffset, 4) * (36 + 10);
        const size_t doorCountOffset = sectorCountOffset + 4 + readUnsigned(bytes, sectorCountOffset, 4) * 120 +
                                       readUnsigned(bytes, 108, 4) + readUnsigned(bytes, 112, 4); // Header's sector and sector light data sizes.
        const size_t decorationCountOffset = doorCountOffset + 4;
        _decorations = decorationCountOffset + 4;
    }

    size_t faceAttributes(int face) const { return _faces + face * 96 + 44; }
    size_t faceExtraId(int face) const { return _faces + face * 96 + 72; }
    size_t extraEvent(int extra) const { return _extras + extra * 36 + 26; }
    size_t extraCountOffset() const { return _extraCountOffset; }
    size_t extras() const { return _extras; }
    size_t decorationFlags(int decoration) const { return _decorations + decoration * 32 + 2; }

 private:
    size_t _faces = 0;
    size_t _extraCountOffset = 0;
    size_t _extras = 0;
    size_t _decorations = 0;
};

/**
 * Offset of a chest item in a DLV, as `deserialize()` reads an `IndoorDelta_MM8`: a 40-byte header, 875 bytes of map
 * outline flags, a word per face and a halfword per decoration of the map's BLV, counted 972-byte actors, counted
 * 112-byte sprites, then counted 5324-byte chests that start with 4 bytes of type and flags and hold 36-byte items.
 *
 * @param bytes                         The DLV.
 * @param faces                         Number of faces in the BLV.
 * @param decorations                   Number of decorations in the BLV.
 * @param chest                         Chest index.
 * @param slot                          Item slot.
 * @return                              Offset of the item, whose first word is its id.
 */
static size_t dlvChestItem(std::string_view bytes, int faces, int decorations, int chest, int slot) {
    size_t offset = 40 + 875 + faces * 4 + decorations * 2;
    offset += 4 + readUnsigned(bytes, offset, 4) * 972;
    offset += 4 + readUnsigned(bytes, offset, 4) * 112;
    return offset + 4 + chest * 5324 + 4 + slot * 36;
}

static size_t dlvFaceAttributes(int face) {
    return 40 + 875 + face * 4;
}

static size_t dlvDecorationFlags(int faces, int decoration) {
    return 40 + 875 + faces * 4 + decoration * 2;
}

static uint32_t randomItem(int level) {
    return static_cast<uint32_t>(-level);
}

static std::string lostChestArtifactFix(std::string_view original) {
    // Chest 2 of the Prison of the Lord of Water has no face. Level 7 random items are always artifacts.
    std::string result(original);
    for (int slot = 0; slot < 6; ++slot)
        replaceUnsigned(&result, dlvChestItem(original, 2057, 1, 2, slot), 4, randomItem(slot == 5 ? 7 : 6), randomItem(5));
    return result;
}

static std::string planeOfEarthFix(std::string_view original) {
    // Extras 294 to 312 are those of faces 3030 to 3048, the chest in sector 23. Event 87 opens chest 6, event 89 chest 8.
    // Face 3025 is a floor in sector 11, next to chest 6.
    const MapFixBlvLayout blv(original);
    std::string result(original);
    setFaceFlags(&result, blv.faceAttributes(3025), kChestFace, false);
    replaceUnsigned(&result, blv.faceExtraId(3025), 2, 293, 0);
    replaceUnsigned(&result, blv.extraEvent(293), 2, 87, 0);
    for (int extra = 294; extra <= 312; ++extra)
        replaceUnsigned(&result, blv.extraEvent(extra), 2, 87, 89);
    return result;
}

static std::string pirateKeepFix(std::string_view original) {
    // Extras 483 to 498 are those of faces 1915 to 1930, the chest in sector 20. Event 84 opens chest 3, event 95 chest 14.
    const MapFixBlvLayout blv(original);
    std::string result(original);
    for (int extra = 483; extra <= 498; ++extra)
        replaceUnsigned(&result, blv.extraEvent(extra), 2, 84, 95);
    return result;
}

static std::string pirateKeepChestsFix(std::string_view original) {
    std::string result(original);
    auto item = [&](int chest, int slot) { return dlvChestItem(original, 2363, 59, chest, slot); };
    for (int slot = 1; slot <= 5; ++slot) // Chest 3's slots 3 to 5 move to 1 to 3.
        result.replace(item(3, slot), 36, slot <= 3 ? std::string(original.substr(item(3, slot + 2), 36)) : std::string(36, '\0'));
    constexpr std::array<int, 4> loot = {4, 4, 3, 2};
    for (int slot = 0; slot < 4; ++slot)
        replaceUnsigned(&result, item(14, slot), 4, 0, randomItem(loot[slot]));
    return result;
}

static std::string churchOfEepFix(std::string_view original) {
    // Faces 330 to 332 are the front of chest 1, which event 82 opens. Faces 330 and 332 have face extras 140 and 141,
    // face 331 has none of its own.
    const MapFixBlvLayout blv(original);
    const size_t extraCount = readUnsigned(original, blv.extraCountOffset(), 4);
    std::string result(original);
    for (int face = 330; face <= 332; ++face)
        setFaceFlags(&result, blv.faceAttributes(face), kChestFace, true);
    replaceUnsigned(&result, blv.extraEvent(140), 2, 0, 82);
    replaceUnsigned(&result, blv.extraEvent(141), 2, 0, 82);
    replaceUnsigned(&result, blv.faceExtraId(331), 2, 0, static_cast<uint32_t>(extraCount));

    std::string extra(36, '\0');
    writeUnsigned(&extra, 12, 2, 331); // Face id.
    writeUnsigned(&extra, 14, 2, 0xFFFF); // No additional bitmap.
    writeUnsigned(&extra, 26, 2, 82); // Event.
    writeUnsigned(&result, blv.extraCountOffset(), 4, static_cast<uint32_t>(extraCount + 1));
    result.insert(blv.extras() + extraCount * (36 + 10), 10, '\0'); // Texture name.
    result.insert(blv.extras() + extraCount * 36, extra);
    return result;
}

static std::string churchOfEepDeltaFix(std::string_view original) {
    std::string result(original);
    for (int face = 330; face <= 332; ++face)
        setFaceFlags(&result, dlvFaceAttributes(face), kChestFace, true);
    return result;
}

static std::string arenaTorchesFix(std::string_view original) {
    // Decoration 0 is the party start, decorations 1 to 31 are the torch01 wall torches.
    const MapFixBlvLayout blv(original);
    if (acceptanceRed("arena-art"))
        return std::string(original);
    std::string result(original);
    for (int decoration = 1; decoration <= 31; ++decoration)
        replaceUnsigned(&result, blv.decorationFlags(decoration), 2, std::to_underlying(LEVEL_DECORATION_INVISIBLE), 0);
    return result;
}

static std::string arenaTorchesDeltaFix(std::string_view original) {
    if (acceptanceRed("arena-art"))
        return std::string(original);
    std::string result(original);
    for (int decoration = 1; decoration <= 31; ++decoration)
        replaceUnsigned(&result, dlvDecorationFlags(293, decoration), 2, std::to_underlying(LEVEL_DECORATION_INVISIBLE), 0); // d42.blv has 293 faces.
    return result;
}

struct MapFixOriginal {
    std::string_view name;
    size_t size;
    std::string_view hash;
    bool mm8::MapFixes::*selected;
    std::string (*fix)(std::string_view);
};

static constexpr std::array<MapFixOriginal, 8> originals = {{
    {"d38.dlv", 162493, "3ef1d9d5d71ee61f6ce357fe129643abc31562e5ef093dbb8bdfefa696103dc1", &mm8::MapFixes::lostChestArtifact,
     &lostChestArtifactFix},
    {"eleme.blv", 791706, "93fec2bb1a1122654cf3d62373ac6617f000b7af926b9c23482cb383f979b1db", &mm8::MapFixes::duplicateChests,
     &planeOfEarthFix},
    {"d32.blv", 506516, "c0ed32e1a10db0fc0432c2ae5baedd0235374460234fa0a108fd8b30f5856ef3", &mm8::MapFixes::duplicateChests,
     &pirateKeepFix},
    {"d32.dlv", 166281, "25d890847fbfe12fb2193ae82b8eca2c88204e039021a1129f437c35926a07ab", &mm8::MapFixes::duplicateChests,
     &pirateKeepChestsFix},
    {"d46.blv", 76254, "39bd7ba97ee42981bf03d7f5e3cbca46a62f705d9af8f3602d9b232600ec7a29", &mm8::MapFixes::chestFrontClick,
     &churchOfEepFix},
    {"d46.dlv", 157269, "c43de14f7434da89446e732c607bf56cce8afde14cec52bc9bcdcdc079d68877", &mm8::MapFixes::chestFrontClick,
     &churchOfEepDeltaFix},
    {"d42.blv", 65448, "2593dfa58d70cbc2c2c277a9b817385cd155681cc195d29d21dbbf5cf949f3e4", &mm8::MapFixes::arenaTorches,
     &arenaTorchesFix},
    {"d42.dlv", 156483, "fd458bdc387bc11e485354b57b4f447fecebf75bc1bdf4b5b20394cceced1911", &mm8::MapFixes::arenaTorches,
     &arenaTorchesDeltaFix},
}};

std::optional<std::string> mm8::patchedMapFile(GameTitle title, std::string_view filename, std::string_view original,
                                               const MapFixes &fixes) {
    if (title != GameTitle::MM8)
        return std::nullopt;
    for (const MapFixOriginal &file : originals)
        if (fixes.*file.selected && ascii::noCaseEquals(filename, file.name) && original.size() == file.size && sha256(original) == file.hash)
            return file.fix(original);
    return std::nullopt;
}

void mm8::applyMapFixes(LodReader *games, GameTitle title, const MapFixes &fixes) {
    if (title != GameTitle::MM8)
        return;
    assert(games && games->isOpen());
    for (const MapFixOriginal &file : originals) {
        if (!(fixes.*file.selected) || !games->exists(file.name))
            continue;
        const Blob entry = games->read(file.name);
        if (auto fixed = patchedMapFile(title, file.name, lod::decodeMaybeCompressed(entry).str(), fixes))
            games->overrideFile(file.name, lod::encodeCompressed(Blob::fromString(std::move(*fixed))).withDisplayPath(entry.displayPath()));
    }
}
