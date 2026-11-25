#include <limits>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6BeaconSection.h"

static mm6::SavedBeacons twoBeacons() {
    mm6::SavedBeacon beacon;
    beacon.map = "oute3.odm";
    beacon.expires = Time::fromDays(50);
    beacon.position = Vec3f(123.5f, -42, 900);
    beacon.yaw = 1024;
    beacon.pitch = -20;
    beacon.rgba.resize(92 * 68 * 4);
    for (std::size_t i = 0; i < beacon.rgba.size(); i++)
        beacon.rgba[i] = i % 256;
    mm6::SavedBeacons result = {beacon};
    beacon.character = 3;
    beacon.slot = 4;
    beacon.map = "d02.blv";
    beacon.unknown = 23;
    result.push_back(beacon);
    return result;
}

UNIT_TEST(MM6BeaconSection, RoundTripsLocationsAndPreviews) {
    // A saved beacon keeps its owner, destination, lifetime and preview through the container.
    const mm6::SavedBeacons beacons = twoBeacons();
    mm6::SaveContainer container;
    container.sections.push_back(*mm6::encodeBeaconSection(beacons, GameTitle::MM6));
    EXPECT_FALSE(container.sections[0].required);
    EXPECT_EQ(mm6::decodeBeaconSection(mm6::decodeSaveContainer(mm6::encodeSaveContainer(container)), GameTitle::MM6), beacons);
    EXPECT_EQ(mm6::encodeBeaconSection({}, GameTitle::MM6), std::nullopt);
    EXPECT_EQ(mm6::decodeBeaconSection({}, GameTitle::MM6), mm6::SavedBeacons());
}

UNIT_TEST(MM6BeaconSection, RejectsMalformedSections) {
    // Damaged beacon data refuses a save before it changes the live party.
    const mm6::SaveSection valid = *mm6::encodeBeaconSection(twoBeacons(), GameTitle::MM6);
    auto refused = [&](auto change) {
        mm6::SaveContainer container;
        container.sections.push_back(valid);
        change(&container.sections[0]);
        EXPECT_ANY_THROW((void) mm6::decodeBeaconSection(container, GameTitle::MM6));
    };
    refused([](mm6::SaveSection *section) { section->required = true; });
    refused([](mm6::SaveSection *section) { section->payload[0] = 2; });
    refused([](mm6::SaveSection *section) { section->payload[1] = 0; });
    refused([](mm6::SaveSection *section) { section->payload[1] = 21; });
    refused([](mm6::SaveSection *section) { section->payload[2] = 20; });
    refused([](mm6::SaveSection *section) { section->payload[4] = '/'; });
    refused([](mm6::SaveSection *section) { section->payload.pop_back(); });
    refused([](mm6::SaveSection *section) { section->payload.push_back(0); });
    mm6::SaveContainer duplicate;
    duplicate.sections = {valid, valid};
    EXPECT_ANY_THROW((void) mm6::decodeBeaconSection(duplicate, GameTitle::MM6));
    EXPECT_ANY_THROW((void) mm6::encodeBeaconSection(twoBeacons(), GameTitle::MM7));
    EXPECT_ANY_THROW((void) mm6::decodeBeaconSection({}, GameTitle::MM7));
}

UNIT_TEST(MM6BeaconSection, RejectsUnrepresentableEntries) {
    // Invalid owners and previews cannot be written as beacons another session could load.
    auto refused = [&](auto change) {
        mm6::SavedBeacons beacons = twoBeacons();
        change(&beacons);
        EXPECT_ANY_THROW((void) mm6::encodeBeaconSection(beacons, GameTitle::MM6));
    };
    refused([](mm6::SavedBeacons *beacons) { (*beacons)[0].character = -1; });
    refused([](mm6::SavedBeacons *beacons) { (*beacons)[0].slot = 5; });
    refused([](mm6::SavedBeacons *beacons) { (*beacons)[0].expires = Time(); });
    refused([](mm6::SavedBeacons *beacons) { (*beacons)[0].position.x = std::numeric_limits<float>::infinity(); });
    refused([](mm6::SavedBeacons *beacons) { (*beacons)[0].rgba.pop_back(); });
    refused([](mm6::SavedBeacons *beacons) { beacons->push_back((*beacons)[0]); });
}
