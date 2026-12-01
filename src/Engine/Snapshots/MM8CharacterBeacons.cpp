#include "MM8CharacterBeacons.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

#include "MM8CharacterRecord.h"

static constexpr size_t beaconOffset = 0x1C98;
static constexpr size_t beaconStride = 28;
static_assert(beaconOffset + 5 * beaconStride == 0x1D24);
static_assert(std::is_nothrow_move_assignable_v<Character>);

static uint64_t readUnsigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= std::to_integer<uint64_t>(bytes[offset + i]) << (8 * i);
    return result;
}

static int64_t readSigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    const uint64_t value = readUnsigned(bytes, offset, width);
    if (width == 8)
        return std::bit_cast<int64_t>(value);
    if (width == 4)
        return std::bit_cast<int32_t>(static_cast<uint32_t>(value));
    return std::bit_cast<int16_t>(static_cast<uint16_t>(value));
}

static MM8CharacterBeacon readBeacon(std::span<const std::byte> bytes) {
    MM8CharacterBeacon result;
    result.expireTimeTicks = readSigned(bytes, 0, 8);
    for (size_t i = 0; i < 3; ++i)
        result.position[i] = readSigned(bytes, 8 + 4 * i, 4);
    result.yaw = readSigned(bytes, 20, 2);
    result.pitch = readSigned(bytes, 22, 2);
    result.unknown = readUnsigned(bytes, 24, 2);
    result.mapIndex = readSigned(bytes, 26, 2);
    return result;
}

static void requireWidths(const MM8CharacterBeacon &beacon) {
    for (int64_t value : beacon.position)
        if (value < INT32_MIN || value > INT32_MAX)
            throw Exception("MM8 beacon position exceeds native signed32 capacity");
    for (int64_t value : {beacon.yaw, beacon.pitch, beacon.mapIndex})
        if (value < INT16_MIN || value > INT16_MAX)
            throw Exception("MM8 beacon angle/map field exceeds native signed16 capacity");
    if (beacon.unknown > UINT16_MAX)
        throw Exception("MM8 beacon opaque word exceeds native unsigned16 capacity");
}

static void writeInteger(std::span<std::byte> bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        bytes[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 255);
}

static void writeBeacon(const MM8CharacterBeacon &beacon, std::span<std::byte> bytes) {
    writeInteger(bytes, 0, 8, static_cast<uint64_t>(beacon.expireTimeTicks));
    for (size_t i = 0; i < 3; ++i)
        writeInteger(bytes, 8 + 4 * i, 4, static_cast<uint64_t>(beacon.position[i]));
    writeInteger(bytes, 20, 2, static_cast<uint64_t>(beacon.yaw));
    writeInteger(bytes, 22, 2, static_cast<uint64_t>(beacon.pitch));
    writeInteger(bytes, 24, 2, beacon.unknown);
    writeInteger(bytes, 26, 2, static_cast<uint64_t>(beacon.mapIndex));
}

static void requirePreviewPolicy(const MM8BeaconPreviews &previews) {
    if (previews.policy != MM8BeaconPreviewPolicy::DETACHED && previews.policy != MM8BeaconPreviewPolicy::REQUIRE_LIVE)
        throw Exception("Unknown MM8 beacon preview policy");
    const size_t separator = previews.characterIdentity.find(':');
    if (separator == std::string::npos || separator == 0 || separator + 1 == previews.characterIdentity.size() ||
        std::ranges::any_of(previews.characterIdentity, [](unsigned char c) { return c < 32 || c == 127; }))
        throw Exception("MM8 beacon preview binding needs a stable namespaced character identity");
}

static void requirePreview(const std::shared_ptr<GraphicsImage> &image, MM8BeaconPreviewPolicy policy) {
    if (policy == MM8BeaconPreviewPolicy::DETACHED)
        return;
    if (!image || image->rgba().size() != Sizei(92, 68))
        throw Exception("Live MM8 beacon needs a decoded92x68 image bound to this character and slot");
}

static float requireFloatCoordinate(int64_t value) {
    if (static_cast<double>(static_cast<float>(value)) != static_cast<double>(value))
        throw Exception("Native MM8 beacon position has no exact runtime float representation");
    return static_cast<float>(value);
}

static int64_t captureCoordinate(float value) {
    const double widened = value;
    if (!std::isfinite(widened) || widened < INT32_MIN || widened > INT32_MAX || std::trunc(widened) != widened)
        throw Exception("Runtime MM8 beacon position has no exact signed32 native encoding");
    return static_cast<int64_t>(widened);
}

MM8BeaconContext::MM8BeaconContext(GameTitle title, size_t sourceDirectoryEntries,
                                 std::span<const MM8BeaconMapBinding> bindings) : _bindings(bindings.begin(), bindings.end()) {
    if (title != GameTitle::MM8)
        throw Exception("Native beacon map bindings require MM8");
    for (size_t i = 0; i < _bindings.size(); ++i) {
        auto &binding = _bindings[i];
        binding.filename = ascii::toLower(binding.filename);
        if (binding.nativeIndex < 0 || binding.nativeIndex > INT16_MAX ||
            static_cast<size_t>(binding.nativeIndex) >= sourceDirectoryEntries || binding.mapId == MAP_INVALID ||
            binding.filename.size() <= 4 || binding.filename.size() > 31 ||
            (!binding.filename.ends_with(".blv") && !binding.filename.ends_with(".odm")) ||
            std::ranges::any_of(binding.filename, [](unsigned char c) { return c < 32 || c > 126 || c == '/' || c == '\\' || c == ':'; }))
            throw Exception("Invalid native Games LOD base-map binding");
        for (size_t j = 0; j < i; ++j)
            if (_bindings[j].nativeIndex == binding.nativeIndex || _bindings[j].filename == binding.filename || _bindings[j].mapId == binding.mapId)
                throw Exception("Ambiguous native Games LOD map index, filename or runtime binding");
    }
}

const MM8BeaconMapBinding &MM8BeaconContext::nativeMap(int nativeIndex) const {
    const auto found = std::ranges::find(_bindings, nativeIndex, &MM8BeaconMapBinding::nativeIndex);
    if (found == _bindings.end())
        throw Exception("Native beacon map index has no original archive/base-map binding");
    return *found;
}

const MM8BeaconMapBinding &MM8BeaconContext::runtimeMap(MapId mapId) const {
    const auto found = std::ranges::find(_bindings, mapId, &MM8BeaconMapBinding::mapId);
    if (found == _bindings.end())
        throw Exception("Runtime beacon map has no original native Games LOD binding");
    return *found;
}

MM8CharacterBeacons readMM8CharacterBeacons(const MM8CharacterRecord &src) {
    MM8CharacterBeacons result;
    for (size_t i = 0; i < result.beacons.size(); ++i)
        result.beacons[i] = readBeacon(src.bytes().subspan(beaconOffset + i * beaconStride, beaconStride));
    return result;
}

void replaceMM8CharacterBeacons(const MM8CharacterBeacons &fields, MM8CharacterRecord *dst) {
    for (const auto &beacon : fields.beacons)
        requireWidths(beacon);
    const auto original = dst->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    for (size_t i = 0; i < fields.beacons.size(); ++i)
        writeBeacon(fields.beacons[i], std::span(reinterpret_cast<std::byte *>(bytes.data()) + beaconOffset + i * beaconStride, beaconStride));
    MM8CharacterRecord staged;
    deserialize(Blob::fromString(std::move(bytes)), &staged);
    *dst = std::move(staged);
}

void applyMM8CharacterBeacons(const MM8CharacterRecord &src, const MM8BeaconContext &context,
                            const MM8BeaconPreviews &previews, Character *dst) {
    requirePreviewPolicy(previews);
    const auto fields = readMM8CharacterBeacons(src);
    Character staged = *dst;
    for (size_t i = 0; i < fields.beacons.size(); ++i) {
        const auto &source = fields.beacons[i];
        std::memcpy(staged.mm8BeaconBacking[i].data(), src.bytes().data() + beaconOffset + i * beaconStride, beaconStride);
        staged.vBeacons[i].reset();
        if (source.expireTimeTicks == 0)
            continue;
        if (source.expireTimeTicks < 0)
            throw Exception("Negative native beacon presence is outside supported runtime Time semantics");
        const auto &map = context.nativeMap(static_cast<int>(source.mapIndex));
        requirePreview(previews.images[i], previews.policy);
        LloydBeacon beacon;
        beacon.uBeaconTime = Time::fromTicks(source.expireTimeTicks);
        beacon._partyPos = Vec3f(requireFloatCoordinate(source.position[0]), requireFloatCoordinate(source.position[1]), requireFloatCoordinate(source.position[2]));
        beacon._partyViewYaw = static_cast<int16_t>(source.yaw);
        beacon._partyViewPitch = static_cast<int16_t>(source.pitch);
        beacon.unknown = static_cast<uint16_t>(source.unknown);
        beacon.mapId = map.mapId;
        beacon.image = previews.images[i];
        staged.vBeacons[i] = std::move(beacon);
    }
    *dst = std::move(staged);
}

void captureMM8CharacterBeacons(const Character &src, const MM8CharacterRecord &original,
                              const MM8BeaconContext &context, const MM8BeaconPreviews &previews,
                              MM8CharacterRecord *dst) {
    requirePreviewPolicy(previews);
    MM8CharacterBeacons fields;
    for (size_t i = 0; i < fields.beacons.size(); ++i) {
        auto &target = fields.beacons[i];
        target = readBeacon(src.mm8BeaconBacking[i]);
        if (!src.vBeacons[i]) {
            if (target.expireTimeTicks != 0)
                throw Exception("Absent MM8 beacon retained nonzero expiry without an owned cleanup operation");
            continue;
        }
        const LloydBeacon &source = *src.vBeacons[i];
        if (source.uBeaconTime.ticks() <= 0)
            throw Exception("Present runtime MM8 beacon needs positive expiry");
        requirePreview(source.image, previews.policy);
        target.expireTimeTicks = source.uBeaconTime.ticks();
        target.position = {captureCoordinate(source._partyPos.x), captureCoordinate(source._partyPos.y), captureCoordinate(source._partyPos.z)};
        target.yaw = source._partyViewYaw;
        target.pitch = source._partyViewPitch;
        target.unknown = source.unknown;
        target.mapIndex = context.runtimeMap(source.mapId).nativeIndex;
    }
    MM8CharacterRecord staged = original;
    replaceMM8CharacterBeacons(fields, &staged);
    *dst = std::move(staged);
}
