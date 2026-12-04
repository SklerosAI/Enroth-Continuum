#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/PartyCharacters.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Library/Image/Pcx.h"

#include "Utility/Exception.h"
#include "Utility/String/Format.h"

class MM8TestPreviewLoader : public ImageLoader {
 public:
    explicit MM8TestPreviewLoader(Sizei size, Color color = Color(19, 67, 211))
        : ImageLoader(nullptr, "test-preview"), _size(size), _color(color) {}
    virtual RgbaImage loadRgba() override { return RgbaImage::solid(_color, _size); }
    virtual Sizei loadSize() override { return _size; }
 private:
    Sizei _size;
    Color _color;
};

static std::shared_ptr<GraphicsImage> preview(Sizei size = {92, 68}, Color color = Color(19, 67, 211)) {
    return GraphicsImage::Create(std::make_unique<MM8TestPreviewLoader>(size, color));
}

static MM8PartyRecord beaconParty() {
    MM8PartyRecord result(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    for (int roster : {0, 9, 10, 49}) {
        auto character = result.character(roster);
        MM8CharacterBeacons fields;
        fields.beacons[roster % 2 ? 4 : 0].expireTimeTicks = 100;
        replaceMM8CharacterBeacons(fields, &character);
        result.replaceCharacter(roster, character);
    }
    return result;
}

static MM8SaveEnvelope container(std::vector<MM8SaveEnvelopeFile> previews) {
    // Container-only synthetic owners. These zero payloads are not a semantic session or new-game seed.
    constexpr std::array<std::pair<const char *, size_t>, 7> required = {{
        {"header.bin", 100}, {"party.bin", 598132}, {"clock.bin", 40}, {"overlay.bin", 1008},
        {"npcdata.bin", 41876}, {"npcgroup.bin", 102}, {"schedule.bin", 324},
    }};
    for (const auto &[key, size] : required)
        previews.push_back({key, Blob::fromString(std::string(size, '\0'))});
    MM8SaveEnvelope result;
    buildMM8SaveEnvelope(previews, &result);
    return result;
}

static std::unique_ptr<PartyCharacters> characters() {
    auto result = std::make_unique<PartyCharacters>();
    result->configureForTitle(GameTitle::MM8);
    for (int roster : {0, 9, 10, 49}) {
        LloydBeacon beacon;
        beacon.uBeaconTime = Time::fromTicks(100);
        beacon.image = preview();
        result->rosterAt(roster).vBeacons[roster % 2 ? 4 : 0] = std::move(beacon);
    }
    return result;
}

UNIT_TEST(MM8BeaconResources, NativeKeysAndCpuPixelsSurviveContainerDestruction) {
    const auto source = characters();
    auto files = captureMM8BeaconResources(*source);
    ASSERT_EQ(files.size(), 4);
    EXPECT_EQ(files[0].name, "lloyd000.pcx");
    EXPECT_EQ(files[1].name, "lloyd094.pcx");
    EXPECT_EQ(files[2].name, "lloyd100.pcx");
    EXPECT_EQ(files[3].name, "lloyd494.pcx");
    auto envelope = container(std::move(files));
    auto decoded = decodeMM8BeaconResources(beaconParty(), envelope);
    envelope = MM8SaveEnvelope();
    EXPECT_EQ(decoded[49].characterIdentity, "mm8:roster-49");
    EXPECT_EQ(decoded[49].policy, MM8BeaconPreviewPolicy::REQUIRE_LIVE);
    for (int roster : {0, 9, 10, 49}) {
        const auto image = decoded[roster].images[roster % 2 ? 4 : 0];
        ASSERT_TRUE(image);
        EXPECT_EQ(image->size(), Sizei(92, 68));
        EXPECT_TRUE(std::ranges::all_of(image->rgba().pixels(), [](Color color) { return color == Color(19, 67, 211); }));
    }
    EXPECT_THROW(mm8NativeBeaconImageName(50, 0), Exception);
    EXPECT_THROW(mm8NativeBeaconImageName(0, 5), Exception);
}

UNIT_TEST(MM8BeaconResources, LateMissingWrongSizeAndTruncatedPixelsRefuseWithoutChangingResources) {
    const auto source = characters();
    auto envelope = container(captureMM8BeaconResources(*source));
    envelope.upsert("lloyd111.pcx", Blob::fromString("unrelated dormant preview"));
    const auto previous = decodeMM8BeaconResources(beaconParty(), envelope);
    const auto retained = previous[49].images[4];
    const Blob good = envelope.read("lloyd494.pcx");
    envelope.removeOwnedOptional("lloyd494.pcx");
    EXPECT_THROW(decodeMM8BeaconResources(beaconParty(), envelope), Exception);
    envelope.upsert("lloyd494.pcx", pcx::encode(RgbaImage::solid(Color(1, 2, 3), 91, 68)));
    EXPECT_THROW(decodeMM8BeaconResources(beaconParty(), envelope), Exception);
    envelope.upsert("lloyd494.pcx", Blob::fromString(std::string(good.str().substr(0, 128))));
    Blob before;
    serialize(envelope, &before);
    EXPECT_THROW(decodeMM8BeaconResources(beaconParty(), envelope), Exception);
    Blob after;
    serialize(envelope, &after);
    EXPECT_EQ(before.str(), after.str());
    EXPECT_EQ(envelope.read("lloyd111.pcx").str(), "unrelated dormant preview");
    EXPECT_EQ(previous[49].images[4], retained);
    EXPECT_EQ(retained->rgba().pixels().front(), Color(19, 67, 211));
}

UNIT_TEST(MM8BeaconResources, LateMissingAndWrongSizeCurrentImagesRefuseWithoutSourceMutation) {
    const auto source = characters();
    auto &last = *source->rosterAt(49).vBeacons[4];
    const auto image = last.image;
    last.image.reset();
    EXPECT_THROW(captureMM8BeaconResources(*source), Exception);
    last.image = preview({92, 67});
    EXPECT_THROW(captureMM8BeaconResources(*source), Exception);
    EXPECT_EQ(last.uBeaconTime.ticks(), 100);
    last.image = image;
    EXPECT_EQ(captureMM8BeaconResources(*source).size(), 4);
    PartyCharacters legacy;
    legacy.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(captureMM8BeaconResources(legacy), Exception);
}

UNIT_TEST(MM8BeaconResources, AllFiftyByFiveNativeKeysBindDistinctPixelsToTheirRetainedOwners) {
    auto source = std::make_unique<PartyCharacters>();
    source->configureForTitle(GameTitle::MM8);
    MM8PartyRecord party(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    for (int roster = 0; roster < 50; ++roster) {
        auto record = party.character(roster);
        MM8CharacterBeacons fields;
        for (int slot = 0; slot < 5; ++slot) {
            const Color color(static_cast<uint8_t>(roster + 1), static_cast<uint8_t>(slot + 1),
                              static_cast<uint8_t>(1 + 5 * roster + slot));
            fields.beacons[slot].expireTimeTicks = 1000 + 5 * roster + slot;
            fields.beacons[slot].mapIndex = 3;
            LloydBeacon beacon;
            beacon.uBeaconTime = Time::fromTicks(fields.beacons[slot].expireTimeTicks);
            beacon.image = preview({92, 68}, color);
            source->rosterAt(roster).vBeacons[slot] = std::move(beacon);
        }
        replaceMM8CharacterBeacons(fields, &record);
        party.replaceCharacter(roster, record);
    }
    auto files = captureMM8BeaconResources(*source);
    ASSERT_EQ(files.size(), 250);
    std::set<std::string> names;
    for (int roster = 0; roster < 50; ++roster) {
        for (int slot = 0; slot < 5; ++slot) {
            // Native412EA7 formats lloyd%02d%d.pcx from retained roster index and beacon slot.
            const std::string expected = fmt::format("lloyd{:02}{}.pcx", roster, slot);
            EXPECT_EQ(files[roster * 5 + slot].name, expected);
            EXPECT_TRUE(names.insert(files[roster * 5 + slot].name).second);
        }
    }
    EXPECT_EQ(names.size(), 250);
    auto envelope = container(std::move(files));
    auto decoded = decodeMM8BeaconResources(party, envelope);
    envelope = MM8SaveEnvelope();
    source.reset();

    const std::array<MM8BeaconMapBinding, 1> bindings = {{{3, "fixture.odm", static_cast<MapId>(7)}}};
    const MM8BeaconContext maps(GameTitle::MM8, 4, bindings);
    for (int roster = 0; roster < 50; ++roster) {
        SCOPED_TRACE(roster);
        const auto record = party.character(roster);
        const MM8BeaconPreviews &previews = decoded[roster];
        EXPECT_EQ(previews.characterIdentity, fmt::format("mm8:roster-{}", roster));
        EXPECT_EQ(previews.policy, MM8BeaconPreviewPolicy::REQUIRE_LIVE);
        Character restored;
        applyMM8CharacterBeacons(record, maps, previews, &restored);
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(slot);
            ASSERT_TRUE(restored.vBeacons[slot]);
            const auto image = restored.vBeacons[slot]->image;
            ASSERT_TRUE(image);
            EXPECT_EQ(image, previews.images[slot]);
            EXPECT_EQ(image->size(), Sizei(92, 68));
            const Color expected(static_cast<uint8_t>(roster + 1), static_cast<uint8_t>(slot + 1),
                                 static_cast<uint8_t>(1 + 5 * roster + slot));
            EXPECT_TRUE(std::ranges::all_of(image->rgba().pixels(), [expected](Color color) { return color == expected; }));
        }
        auto recaptured = record;
        captureMM8CharacterBeacons(restored, record, maps, previews, &recaptured);
        EXPECT_TRUE(std::ranges::equal(recaptured.bytes(), record.bytes()));
    }
    // Upper bounds are covered by NativeKeysAndCpuPixelsSurviveContainerDestruction.
    EXPECT_THROW(mm8NativeBeaconImageName(-1, 0), Exception);
    EXPECT_THROW(mm8NativeBeaconImageName(0, -1), Exception);
}
