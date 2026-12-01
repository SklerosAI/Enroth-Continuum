#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8CharacterRecord pattern() {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + (i >> 8) + 31) & 255);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

static std::vector<MM8BeaconMapBinding> bindings() {
    // Deliberately unrelated directory order and runtime IDs, with gaps occupied by non-map archive entries.
    return {{31, "Cave.blv", static_cast<MapId>(2)}, {1, "island.odm", static_cast<MapId>(7)},
            {9, "crypt.blv", static_cast<MapId>(3)}};
}

static MM8BeaconContext context() { return MM8BeaconContext(GameTitle::MM8, 40, bindings()); }

static MM8BeaconPreviews detached() {
    MM8BeaconPreviews result;
    result.characterIdentity = "custom:independent-character";
    return result;
}

static MM8CharacterBeacons fields() {
    MM8CharacterBeacons result;
    for (size_t i = 0; i < 5; ++i) {
        auto &beacon = result.beacons[i];
        beacon.expireTimeTicks = i % 2 ? 0 : 100 + i * 50;
        beacon.position = {INT32_MIN, 16777216, -123 - static_cast<int64_t>(i)};
        beacon.yaw = INT16_MIN + i;
        beacon.pitch = INT16_MAX - i;
        beacon.unknown = UINT16_MAX - i;
        beacon.mapIndex = i % 2 ? INT16_MIN : 31;
    }
    // Dormant payload is arbitrary and is not a live map/coordinate reference until Set replaces it.
    result.beacons[1].position[0] = INT32_MAX;
    result.beacons[3].position[2] = 16777217;
    return result;
}

static MM8CharacterRecord fixture() {
    auto result = pattern();
    replaceMM8CharacterBeacons(fields(), &result);
    return result;
}

static MM8CharacterRecord capture(const Character &src, const MM8CharacterRecord &original) {
    auto result = original;
    captureMM8CharacterBeacons(src, original, context(), detached(), &result);
    return result;
}

class BeaconImageLoader : public ImageLoader {
 public:
    explicit BeaconImageLoader(Sizei size) : ImageLoader(nullptr, "synthetic-beacon"), _size(size) {}
    virtual RgbaImage loadRgba() override { return RgbaImage::solid(Color(), _size.w, _size.h); }
    virtual Sizei loadSize() override { return _size; }
 private:
    Sizei _size;
};

static std::shared_ptr<GraphicsImage> image(Sizei size = Sizei(92, 68)) {
    return GraphicsImage::Create(std::make_unique<BeaconImageLoader>(size));
}

UNIT_TEST(MM8CharacterBeacons, RawArbitraryBitsAndIsolatedLastSlotReplacementPreserveEveryOtherByte) {
    auto original = pattern();
    const std::string before = bytesOf(original);
    replaceMM8CharacterBeacons(readMM8CharacterBeacons(original), &original);
    EXPECT_EQ(bytesOf(original), before);
    auto raw = readMM8CharacterBeacons(original);
    raw.beacons[4] = {INT64_MIN, {INT32_MIN, INT32_MAX, -1}, INT16_MIN, INT16_MAX, UINT16_MAX, INT16_MIN};
    std::string expected = before;
    auto integer = [&expected](size_t offset, size_t width, uint64_t value) {
        for (size_t byte = 0; byte < width; ++byte)
            expected[offset + byte] = static_cast<char>((value >> (8 * byte)) & 255);
    };
    constexpr size_t offset = 0x1C98 + 4 * 28;
    integer(offset, 8, INT64_MIN);
    integer(offset + 8, 4, INT32_MIN);
    integer(offset + 12, 4, INT32_MAX);
    integer(offset + 16, 4, UINT32_MAX);
    integer(offset + 20, 2, 0x8000);
    integer(offset + 22, 2, 0x7FFF);
    integer(offset + 24, 2, 0xFFFF);
    integer(offset + 26, 2, 0x8000);
    replaceMM8CharacterBeacons(raw, &original);
    EXPECT_EQ(bytesOf(original), expected);
    EXPECT_EQ(readMM8CharacterBeacons(original), raw);
}

UNIT_TEST(MM8CharacterBeacons, WidenedRawBoundsRefuseBeforeReplacingAnyBytes) {
    using Mutation = std::function<void(MM8CharacterBeacon *)>;
    std::vector<Mutation> mutations = {
        [](auto *b) { b->yaw = INT16_MIN - 1; }, [](auto *b) { b->yaw = INT16_MAX + 1; },
        [](auto *b) { b->pitch = INT16_MIN - 1; }, [](auto *b) { b->pitch = INT16_MAX + 1; },
        [](auto *b) { b->mapIndex = INT16_MIN - 1; }, [](auto *b) { b->mapIndex = INT16_MAX + 1; },
        [](auto *b) { b->unknown = UINT16_MAX + 1ULL; },
    };
    for (size_t axis = 0; axis < 3; ++axis) {
        mutations.push_back([axis](auto *b) { b->position[axis] = static_cast<int64_t>(INT32_MIN) - 1; });
        mutations.push_back([axis](auto *b) { b->position[axis] = static_cast<int64_t>(INT32_MAX) + 1; });
    }
    for (const auto &mutation : mutations) {
        auto original = pattern();
        const std::string before = bytesOf(original);
        auto raw = readMM8CharacterBeacons(original);
        mutation(&raw.beacons[4]);
        EXPECT_THROW(replaceMM8CharacterBeacons(raw, &original), Exception);
        EXPECT_EQ(bytesOf(original), before);
    }
}

UNIT_TEST(MM8CharacterBeacons, MapContextOwnsOriginalOrderAndRejectsAmbiguousOrNonBaseBindings) {
    auto source = bindings();
    MM8BeaconContext maps(GameTitle::MM8, 40, source);
    source[0] = {5, "changed.blv", static_cast<MapId>(11)};
    EXPECT_EQ(maps.nativeMap(31).mapId, static_cast<MapId>(2));
    EXPECT_EQ(maps.nativeMap(31).filename, "cave.blv");
    EXPECT_EQ(maps.runtimeMap(static_cast<MapId>(7)).nativeIndex, 1);
    EXPECT_THROW(maps.nativeMap(0), Exception);
    EXPECT_THROW(maps.runtimeMap(MAP_INVALID), Exception);
    for (MM8BeaconMapBinding bad : {MM8BeaconMapBinding{-1, "valid.blv", static_cast<MapId>(10)},
                                   {32768, "valid.blv", static_cast<MapId>(10)},
                                   {40, "valid.blv", static_cast<MapId>(10)},
                                   {5, "../valid.blv", static_cast<MapId>(10)},
                                   {5, "valid.ddm", static_cast<MapId>(10)},
                                   {5, "valid.blv", MAP_INVALID},
                                   {31, "other.blv", static_cast<MapId>(10)},
                                   {5, "CAVE.BLV", static_cast<MapId>(10)},
                                   {5, "other.blv", static_cast<MapId>(2)}}) {
        auto duplicate = bindings();
        duplicate.push_back(bad);
        EXPECT_THROW(MM8BeaconContext(GameTitle::MM8, 40, duplicate), Exception);
    }
    EXPECT_THROW(MM8BeaconContext(GameTitle::MM7, 40, bindings()), Exception);
}

UNIT_TEST(MM8CharacterBeacons, PresentAndDormantAbsentSlotsRoundTripWithCopiedOwnersAndNoImplicitImages) {
    const auto original = fixture();
    Character character;
    character.name = "separate owner";
    applyMM8CharacterBeacons(original, context(), detached(), &character);
    for (size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(character.vBeacons[i].has_value(), i % 2 == 0);
        if (character.vBeacons[i]) {
            EXPECT_EQ(character.vBeacons[i]->mapId, static_cast<MapId>(2));
            EXPECT_EQ(character.vBeacons[i]->unknown, UINT16_MAX - i);
            EXPECT_FALSE(character.vBeacons[i]->image); // Explicit DETACHED policy only.
        }
    }
    EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(original));
    Character copied = character;
    auto alias = original;
    captureMM8CharacterBeacons(copied, alias, context(), detached(), &alias);
    EXPECT_EQ(bytesOf(alias), bytesOf(original));
    EXPECT_EQ(character.name, "separate owner");
}

UNIT_TEST(MM8CharacterBeacons, CleanupClearsAllTwentyEightBytesIncludingAlreadyAbsentDormantSlots) {
    const auto original = fixture();
    Character character;
    applyMM8CharacterBeacons(original, context(), detached(), &character);
    character.cleanupMM8Beacons(Time::fromTicks(0));
    EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(original));
    character.cleanupMM8Beacons(Time::fromTicks(100));
    auto expected = fields();
    expected.beacons[1] = {};
    expected.beacons[3] = {};
    auto expectedRecord = original;
    replaceMM8CharacterBeacons(expected, &expectedRecord);
    EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(expectedRecord));
    ASSERT_TRUE(character.vBeacons[0]); // Native equality retains a present beacon.
    character.cleanupMM8Beacons(Time::fromTicks(101));
    expected.beacons[0] = {};
    replaceMM8CharacterBeacons(expected, &expectedRecord);
    EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(expectedRecord));
}

UNIT_TEST(MM8CharacterBeacons, SetRetainsOpaqueWordFromAbsentDormantBackingAndCurrentPresentOwner) {
    const auto original = fixture();
    Character character;
    applyMM8CharacterBeacons(original, context(), detached(), &character);
    LloydBeacon replacement;
    replacement.uBeaconTime = Time::fromTicks(999);
    replacement._partyPos = Vec3f(1, -2, 3);
    replacement._partyViewYaw = -23;
    replacement._partyViewPitch = 45;
    replacement.mapId = static_cast<MapId>(7);
    replacement.unknown = 17; // Native Set may not overwrite the retained word.
    character.replaceMM8Beacon(1, replacement);
    auto expected = fields();
    expected.beacons[1] = {999, {1, -2, 3}, -23, 45, fields().beacons[1].unknown, 1};
    auto expectedRecord = original;
    replaceMM8CharacterBeacons(expected, &expectedRecord);
    EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(expectedRecord));
    character.vBeacons[1]->unknown = 1234;
    character.replaceMM8Beacon(1, replacement);
    EXPECT_EQ(character.vBeacons[1]->unknown, 1234);
    character.cleanupMM8Beacons(Time::fromTicks(1000));
    character.replaceMM8Beacon(1, replacement);
    EXPECT_EQ(character.vBeacons[1]->unknown, 0); // Whole-slot cleanup deliberately erased the dormant word.
    const auto before = character.mm8BeaconBacking;
    EXPECT_THROW(character.replaceMM8Beacon(-1, replacement), Exception);
    EXPECT_THROW(character.replaceMM8Beacon(5, replacement), Exception);
    EXPECT_EQ(character.mm8BeaconBacking, before);
}

UNIT_TEST(MM8CharacterBeacons, LivePreviewBindingValidatesPixelsAndLateMissingPreviewDoesNotPublish) {
    const auto original = fixture();
    auto previews = detached();
    previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    for (auto &preview : previews.images)
        preview = image();
    Character character;
    applyMM8CharacterBeacons(original, context(), previews, &character);
    EXPECT_EQ(character.vBeacons[4]->image, previews.images[4]);
    auto captured = original;
    captureMM8CharacterBeacons(character, original, context(), previews, &captured);
    EXPECT_EQ(bytesOf(captured), bytesOf(original));
    previews.images[4].reset();
    const auto before = character.mm8BeaconBacking;
    EXPECT_THROW(applyMM8CharacterBeacons(original, context(), previews, &character), Exception);
    EXPECT_EQ(character.mm8BeaconBacking, before);
    EXPECT_TRUE(character.vBeacons[4]->image);
    character.vBeacons[4]->image = image(Sizei(91, 68));
    EXPECT_THROW(captureMM8CharacterBeacons(character, original, context(), previews, &captured), Exception);
    EXPECT_EQ(bytesOf(captured), bytesOf(original));
    previews.characterIdentity.clear();
    EXPECT_THROW(applyMM8CharacterBeacons(original, context(), previews, &character), Exception);
}

UNIT_TEST(MM8CharacterBeacons, LateNativeMapPositionAndNegativePresenceRefuseWithoutRuntimePublication) {
    using Mutation = std::function<void(MM8CharacterBeacon *)>;
    const std::vector<Mutation> mutations = {
        [](auto *b) { b->expireTimeTicks = -1; },
        [](auto *b) { b->mapIndex = -1; },
        [](auto *b) { b->mapIndex = 39; },
        [](auto *b) { b->position[2] = 16777217; },
    };
    const auto original = fixture();
    Character character;
    applyMM8CharacterBeacons(original, context(), detached(), &character);
    for (const auto &mutation : mutations) {
        auto raw = fields();
        raw.beacons[0].unknown = 7;
        mutation(&raw.beacons[4]);
        auto malformed = original;
        replaceMM8CharacterBeacons(raw, &malformed);
        EXPECT_THROW(applyMM8CharacterBeacons(malformed, context(), detached(), &character), Exception);
        EXPECT_EQ(bytesOf(capture(character, original)), bytesOf(original));
    }
}

UNIT_TEST(MM8CharacterBeacons, UnexplainedDeletionOrUnrepresentableRuntimePoseRefusesAtomicAliasedCapture) {
    const auto original = fixture();
    using Mutation = std::function<void(Character *)>;
    std::vector<Mutation> mutations = {
        [](auto *c) { c->vBeacons[4].reset(); },
        [](auto *c) { c->vBeacons[4]->uBeaconTime = Time::fromTicks(0); },
        [](auto *c) { c->vBeacons[4]->mapId = static_cast<MapId>(99); },
    };
    for (float value : {0.5f, -0.5f, 2147483648.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
        mutations.push_back([value](auto *c) { c->vBeacons[4]->_partyPos.z = value; });
    for (const auto &mutation : mutations) {
        Character character;
        applyMM8CharacterBeacons(original, context(), detached(), &character);
        character.vBeacons[0]->unknown = 7;
        mutation(&character);
        auto destination = pattern();
        const std::string before = bytesOf(destination);
        EXPECT_THROW(captureMM8CharacterBeacons(character, original, context(), detached(), &destination), Exception);
        EXPECT_EQ(bytesOf(destination), before);
        auto alias = original;
        EXPECT_THROW(captureMM8CharacterBeacons(character, alias, context(), detached(), &alias), Exception);
        EXPECT_EQ(bytesOf(alias), bytesOf(original));
    }
}
