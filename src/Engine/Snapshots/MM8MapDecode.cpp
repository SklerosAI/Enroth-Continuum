#include "MM8MapDecode.h"

#include <zlib.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "Engine/Objects/SpriteEnums.h"

#include "CompositeSnapshots.h"
#include "MM8MapEntityReferences.h"

#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodFormatSnapshots.h"

#include "Utility/Exception.h"
#include "Utility/Streams/MemoryInputStream.h"
#include "Utility/Unaligned.h"

#include "Utility/AcceptanceRed.h"

class MM8MapCursor {
 public:
    explicit MM8MapCursor(const Blob &blob) : _bytes(blob.str()) {}
    size_t position() const { return _offset; }
    size_t remaining() const { return _bytes.size() - _offset; }
    void take(size_t bytes) {
        if (bytes > remaining())
            throw Exception("Truncated MM8 map wire records");
        _offset += bytes;
    }
    void records(size_t count, size_t stride) {
        if (!stride || count > remaining() / stride)
            throw Exception("MM8 map count exceeds remaining wire records");
        take(count * stride);
    }
    size_t counted(size_t stride) {
        const size_t count = read<uint32_t>();
        records(count, stride);
        return count;
    }
    template<class T>
    T read() {
        const size_t start = _offset;
        take(sizeof(T));
        return readUnaligned<T>(_bytes.data() + start);
    }
    void finish() const {
        if (remaining())
            throw Exception("Trailing bytes after MM8 map wire records");
    }

 private:
    std::string_view _bytes;
    size_t _offset = 0;
};

Blob decodeMM8MapEntry(const Blob &src) {
    if (src.size() > MM8_MAX_MAP_ENTRY_BYTES)
        throw Exception("MM8 map entry exceeds the source-size policy");
    size_t headerSize = 0;
    uint32_t dataSize = 0;
    uint32_t decodedSize = 0;
    if (lod::detectCompressedData(src)) {
        const auto header = readUnaligned<LodCompressionHeader_MM6>(src.data());
        headerSize = sizeof(header);
        dataSize = header.dataSize;
        decodedSize = header.decompressedSize;
        if (dataSize != src.size() - headerSize && dataSize != src.size())
            throw Exception("MM8 compressed map entry has inconsistent payload framing");
    } else if (lod::detectCompressedPseudoImage(src)) {
        const auto header = readUnaligned<LodImageHeader_MM6>(src.data());
        headerSize = sizeof(header);
        dataSize = header.dataSize;
        decodedSize = header.decompressedSize;
    } else {
        return Blob::share(src);
    }
    if (decodedSize > MM8_MAX_MAP_ENTRY_BYTES)
        throw Exception("MM8 compressed map entry declares excessive output");
    Blob payload = src.subBlob(headerSize);
    if (!decodedSize)
        return payload; // Native uncompressed wrapper; whole-entry dataSize workaround already checked above.
    std::string output(decodedSize, '\0');
    uLongf outputSize = decodedSize;
    uLong inputSize = payload.size();
    const int status = ::uncompress2(reinterpret_cast<Bytef *>(output.data()), &outputSize,
        static_cast<const Bytef *>(payload.data()), &inputSize);
    if (status != Z_OK || outputSize != decodedSize || inputSize != payload.size())
        throw Exception("MM8 compressed map entry violates its bounded output or exact stream framing");
    return Blob::fromString(std::move(output)).withDisplayPath(src.displayPath());
}

static void validateIndoorSizes(const BLVHeader_MM7 &header) {
    for (int32_t size : {header.faceDataSizeBytes, header.sectorDataSizeBytes, header.sectorLightDataSizeBytes, header.doorsDataSizeBytes})
        if (size < 0 || size % 2)
            throw Exception("MM8 indoor data size is negative or not word-aligned");
}

static void preflightIndoorBase(const Blob &bytes) {
    MM8MapCursor cursor(bytes);
    const auto header = cursor.read<BLVHeader_MM7>();
    validateIndoorSizes(header);
    cursor.counted(sizeof(Vec3s));
    const size_t faces = cursor.counted(sizeof(BLVFace_MM7));
    cursor.take(header.faceDataSizeBytes);
    cursor.records(faces, 10);
    const size_t extras = cursor.counted(sizeof(BLVFaceExtra_MM7));
    cursor.records(extras, 10);
    cursor.counted(sizeof(BLVSector_MM8));
    cursor.take(header.sectorDataSizeBytes);
    cursor.take(header.sectorLightDataSizeBytes);
    cursor.take(sizeof(uint32_t)); // Door records live in the delta, not in this base.
    const size_t decorations = cursor.counted(sizeof(LevelDecoration_MM7));
    cursor.records(decorations, 32);
    cursor.counted(sizeof(BLVLight_MM8));
    cursor.counted(sizeof(BSPNode_MM7));
    cursor.counted(sizeof(SpawnPoint_MM7));
    cursor.counted(sizeof(BLVMapOutline_MM7));
    cursor.finish();
}

static void preflightOutdoorBase(const Blob &bytes) {
    MM8MapCursor cursor(bytes);
    cursor.take(5 * 32 + 4 * sizeof(OutdoorTileType_MM7) + sizeof(uint32_t));
    cursor.take(3 * 128 * 128);
    const size_t normals = cursor.read<uint32_t>();
    cursor.take(128 * 128 * 2 * (sizeof(uint32_t) + sizeof(uint16_t)));
    cursor.records(normals, sizeof(Vec3f));
    const size_t models = cursor.read<uint32_t>();
    const size_t modelOffset = cursor.position();
    cursor.records(models, sizeof(BSPModelData_MM7));
    for (size_t i = 0; i < models; i++) {
        const auto model = readUnaligned<BSPModelData_MM7>(static_cast<const char *>(bytes.data()) + modelOffset + i * sizeof(BSPModelData_MM7));
        cursor.records(model.numVertices, sizeof(Vec3i));
        cursor.records(model.numFaces, sizeof(ODMFace_MM7));
        cursor.records(model.numFaces, sizeof(uint16_t));
        cursor.records(model.numNodes, sizeof(BSPNode_MM7));
        cursor.records(model.numFaces, 10);
    }
    const size_t decorations = cursor.counted(sizeof(LevelDecoration_MM7));
    cursor.records(decorations, 32);
    cursor.counted(sizeof(uint16_t));
    cursor.take(128 * 128 * sizeof(uint32_t));
    cursor.counted(sizeof(SpawnPoint_MM7));
    cursor.finish();
}

void decodeMM8IndoorBase(const Blob &src, IndoorLocation_MM8 *dst) {
    Blob bytes = decodeMM8MapEntry(src);
    preflightIndoorBase(bytes);
    auto staged = std::make_unique<IndoorLocation_MM8>();
    MemoryInputStream input(bytes.data(), bytes.size());
    deserialize(input, staged.get());
    *dst = std::move(*staged);
}

void decodeMM8OutdoorBase(const Blob &src, OutdoorLocation_MM8 *dst) {
    Blob bytes = decodeMM8MapEntry(src);
    preflightOutdoorBase(bytes);
    auto staged = std::make_unique<OutdoorLocation_MM8>();
    MemoryInputStream input(bytes.data(), bytes.size());
    deserialize(input, staged.get());
    *dst = std::move(*staged);
}

static size_t preflightDelta(const Blob &bytes, bool indoor, size_t faces, size_t decorations, size_t doors, size_t doorBytes) {
    MM8MapCursor cursor(bytes);
    cursor.take(sizeof(LocationHeader_MM7));
    cursor.take(indoor ? 875 : 2 * 88 * 11);
    cursor.records(faces, sizeof(uint32_t));
    cursor.records(decorations, sizeof(uint16_t));
    cursor.counted(sizeof(Actor_MM8));
    const size_t spriteCountOffset = cursor.position();
    cursor.counted(sizeof(SpriteObject_MM7));
    cursor.counted(sizeof(Chest_MM7));
    if (indoor) {
        cursor.records(doors, sizeof(BLVDoor_MM7));
        cursor.take(doorBytes);
    }
    cursor.take(sizeof(PersistentVariables_MM7) + sizeof(int64_t) + sizeof(MapWeather_MM7) + 100 * sizeof(MapNote_MM8));
    if (cursor.remaining() == sizeof(int32_t))
        cursor.take(sizeof(int32_t));
    cursor.finish();
    return spriteCountOffset;
}

static Blob repairOriginalGroundItemPids(const Blob &bytes, size_t spriteCountOffset, const MM8MapEntityContext &context) {
    const auto &objects = context.bindings().objects;
    const char *wire = static_cast<const char *>(bytes.data());
    const uint32_t count = readUnaligned<uint32_t>(wire + spriteCountOffset);
    constexpr auto spellFlags = SPRITE_ATTACHED_TO_HEAD | SPRITE_MISSILE | SPRITE_HALT_TURN_BASED;
    std::string repaired;
    for (size_t index = 0; index < count; ++index) {
        const size_t offset = spriteCountOffset + sizeof(count) + index * sizeof(SpriteObject_MM7);
        const auto sprite = readUnaligned<SpriteObject_MM7>(wire + offset);
        if (sprite.objectDescId == 0 || sprite.objectDescId >= objects.size() || objects[sprite.objectDescId].interactable ||
            sprite.containing_item.itemId <= 0 || sprite.uSpellID != 0 || sprite.velocity != Vec3s() || (SpriteAttributes(sprite.uAttributes) & spellFlags))
            continue;
        for (const size_t pidOffset : {offsetof(SpriteObject_MM7, spell_caster_pid), offsetof(SpriteObject_MM7, spell_target_pid)}) {
            if (readUnaligned<uint32_t>(wire + offset + pidOffset) <= UINT16_MAX)
                continue;
            if (repaired.empty())
                repaired = bytes.str();
            if (!acceptanceRed("original-pid"))
                writeUnaligned(uint32_t{}, repaired.data() + offset + pidOffset);
        }
    }
    return Blob::fromString(std::move(repaired)).withDisplayPath(bytes.displayPath());
}

template<class Base, class NativeBase, class Delta>
static Blob decodeDelta(const Blob &bytes, const NativeBase &base, size_t spriteCountOffset, const MM8MapEntityContext *original, Delta *dst) {
    Blob repaired = original ? repairOriginalGroundItemPids(bytes, spriteCountOffset, *original) : Blob();
    const Blob &wire = repaired.empty() ? bytes : repaired;
    auto staged = std::make_unique<Delta>();
    MemoryInputStream input(wire.data(), wire.size());
    deserialize(input, staged.get(), tags::context(static_cast<const Base &>(base)));
    *dst = std::move(*staged);
    return repaired;
}

static Blob decodeIndoorDelta(const Blob &src, const IndoorLocation_MM8 &base, const MM8MapEntityContext *original, IndoorDelta_MM8 *dst) {
    validateIndoorSizes(base.header);
    Blob bytes = decodeMM8MapEntry(src);
    const size_t sprites = preflightDelta(bytes, true, base.faces.size(), base.decorations.size(), base.doorCount, base.header.doorsDataSizeBytes);
    return decodeDelta<IndoorLocation_MM7>(bytes, base, sprites, original, dst);
}

static Blob decodeOutdoorDelta(const Blob &src, const OutdoorLocation_MM8 &base, const MM8MapEntityContext *original, OutdoorDelta_MM8 *dst) {
    Blob bytes = decodeMM8MapEntry(src);
    size_t faces = 0;
    for (const auto &model : base.models) {
        if (model.numFaces > MM8_MAX_MAP_ENTRY_BYTES / sizeof(uint32_t) - faces)
            throw Exception("MM8 outdoor base face total exceeds map entry capacity");
        faces += model.numFaces;
    }
    const size_t sprites = preflightDelta(bytes, false, faces, base.decorations.size(), 0, 0);
    return decodeDelta<OutdoorLocation_MM7>(bytes, base, sprites, original, dst);
}

void decodeMM8IndoorDelta(const Blob &src, const IndoorLocation_MM8 &base, IndoorDelta_MM8 *dst) {
    (void)decodeIndoorDelta(src, base, nullptr, dst);
}

void decodeMM8OutdoorDelta(const Blob &src, const OutdoorLocation_MM8 &base, OutdoorDelta_MM8 *dst) {
    (void)decodeOutdoorDelta(src, base, nullptr, dst);
}

Blob decodeMM8OriginalIndoorDelta(const Blob &src, const IndoorLocation_MM8 &base, const MM8MapEntityContext &context, IndoorDelta_MM8 *dst) {
    return decodeIndoorDelta(src, base, &context, dst);
}

Blob decodeMM8OriginalOutdoorDelta(const Blob &src, const OutdoorLocation_MM8 &base, const MM8MapEntityContext &context, OutdoorDelta_MM8 *dst) {
    return decodeOutdoorDelta(src, base, &context, dst);
}
