#include <string>
#include <array>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8SessionSchema, RequiredForkOwnerDeclarationHasExplicitVersionTitleAndFeatures) {
    const auto bytes = makeMM8SessionSchema(GameTitle::MM8);
    ASSERT_EQ(bytes.size(), 16);
    EXPECT_EQ(bytes.str().substr(0, 4), "EC8S");
    EXPECT_NO_THROW(requireMM8SessionSchema(bytes, GameTitle::MM8));
    EXPECT_THROW(makeMM8SessionSchema(GameTitle::MM7), Exception);
    EXPECT_THROW(requireMM8SessionSchema(bytes, GameTitle::MM6), Exception);
    for (size_t offset : {size_t(0), size_t(4), size_t(8), size_t(12), size_t(15)}) {
        std::string invalid(bytes.str());
        invalid[offset] ^= offset == 12 ? 1 : 2;
        EXPECT_THROW(requireMM8SessionSchema(Blob::view(invalid), GameTitle::MM8), Exception);
    }
    EXPECT_THROW(requireMM8SessionSchema(Blob::view(bytes.str().substr(0, 15)), GameTitle::MM8), Exception);
    EXPECT_THROW(requireMM8SessionSchema(Blob::fromString(std::string(bytes.str()) + "tail"), GameTitle::MM8), Exception);
}

UNIT_TEST(MM8SessionSchema, AdditionalBodiesRequireTheirExplicitFeatureWithoutChangingNativeBytes) {
    const auto native = makeMM8SessionSchema(GameTitle::MM8);
    const std::string expected("EC8S\x01\0\0\0\x08\0\0\0\x01\0\0\0", 16);
    EXPECT_EQ(native.str(), expected);
    EXPECT_FALSE(readMM8SessionSchema(native, GameTitle::MM8).requiresExtendedRoster);
    auto extended = makeMM8SessionSchema(GameTitle::MM8, true);
    EXPECT_TRUE(readMM8SessionSchema(extended, GameTitle::MM8).requiresExtendedRoster);
    EXPECT_TRUE(readMM8SessionSchema(extended, GameTitle::MM8).requiresFork);
    for (unsigned char flags : {0, 2, 4, 8, 254}) {
        std::string invalid(extended.str());
        invalid[12] = flags;
        EXPECT_THROW(readMM8SessionSchema(Blob::view(invalid), GameTitle::MM8), Exception);
    }
}

static MM8SaveEnvelope schemaPacket() {
    const std::array<MM8SaveEnvelopeFile, 7> files = {{
        {"party.bin", Blob::fromString(std::string(598132, '\0'))}, {"header.bin", Blob::fromString(std::string(100, '\0'))},
        {"clock.bin", Blob::fromString(std::string(40, '\0'))}, {"schedule.bin", Blob::fromString(std::string(324, '\0'))},
        {"overlay.bin", Blob::fromString(std::string(1008, '\0'))}, {"npcdata.bin", Blob::fromString(std::string(41876, '\0'))},
        {"npcgroup.bin", Blob::fromString(std::string(102, '\0'))},
    }};
    MM8SaveEnvelope result;
    buildMM8SaveEnvelope(files, &result);
    return result;
}

UNIT_TEST(MM8SessionSchema, RequiredOwnerPairingIsCheckedBeforeBodyOrNativeEmptyAdmission) {
    auto packet = schemaPacket();
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresFork); // Explicit earlier-port neutral compatibility.
    packet.upsert("ec8fork.bin", Blob::fromString("payload validated by its separate owner"));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8));
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresExtendedRoster);
    packet.upsert("ec8chars.bin", Blob::fromString("additional body bytes have their separate semantic preflight"));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8, true));
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresExtendedRoster);
    packet.removeOwnedOptional("ec8chars.bin");
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8chars.bin", Blob::fromString("opaque"));
    packet.removeOwnedOptional("ec8session.bin");
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
}

UNIT_TEST(MM8SessionSchema, ActiveCarrierRequiresFeatureAndInactivePacketsRetainTheirOriginalSchema) {
    auto packet = schemaPacket();
    packet.upsert("ec8fork.bin", Blob::fromString("separately validated owner"));
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8));
    auto party = MM8PartyRecord(packet.read("party.bin"));
    auto continuation = readMM8PartyContinuation(party);
    continuation.partyFlags |= 0x800;
    continuation.carriedSpriteIndex = 0;
    replaceMM8PartyContinuation(continuation, &party);
    packet.upsert("party.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(party.bytes().data()), party.bytes().size())));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    const auto required = makeMM8SessionSchema(GameTitle::MM8, false, true);
    EXPECT_EQ(static_cast<unsigned char>(required.str()[12]), 5); // Older readers accept only1/3 and refuse this packet.
    packet.upsert("ec8session.bin", Blob::share(required));
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresSpriteCarrier);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresExtendedRoster);
    continuation.partyFlags &= ~0x800;
    replaceMM8PartyContinuation(continuation, &party);
    packet.upsert("party.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(party.bytes().data()), party.bytes().size())));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8));
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresSpriteCarrier);
}

UNIT_TEST(MM8SessionSchema, ClassFormsRequireTheirCompleteOwnerWithoutChangingNativeDeclarations) {
    auto packet = schemaPacket();
    packet.upsert("ec8fork.bin", Blob::fromString("separately validated owner"));
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8, false, false, true));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8forms.bin", Blob::fromString("separately validated complete class owner"));
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresClassForms);
    EXPECT_EQ(static_cast<unsigned char>(packet.read("ec8session.bin").str()[12]), 9);
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
}

UNIT_TEST(MM8SessionSchema, AppearanceStateAndItsRequiredCapabilityMustAppearTogether) {
    auto packet = schemaPacket();
    packet.upsert("ec8fork.bin", Blob::fromString("separately validated fork owner"));
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8));
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresAppearances);
    packet.upsert("ec8looks.bin", Blob::fromString("separately validated appearance owner"));
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    packet.upsert("ec8session.bin", makeMM8SessionSchema(GameTitle::MM8, false, false, false, true));
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresAppearances);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresClassForms);
    packet.removeOwnedOptional("ec8looks.bin");
    EXPECT_THROW(readMM8SessionOwnerFeatures(packet), Exception);
    const auto all = readMM8SessionSchema(makeMM8SessionSchema(GameTitle::MM8, true, true, true, true), GameTitle::MM8);
    EXPECT_TRUE(all.requiresAppearances && all.requiresClassForms && all.requiresExtendedRoster && all.requiresSpriteCarrier);
}

UNIT_TEST(MM8SessionSchema, LargeEnvelopeCapabilityIsExplicitAndOlderDeclarationsStayUnchanged) {
    const auto ordinary = makeMM8SessionSchema(GameTitle::MM8);
    EXPECT_EQ(static_cast<unsigned char>(ordinary.str()[12]), 1);
    EXPECT_FALSE(readMM8SessionSchema(ordinary, GameTitle::MM8).requiresLargeEnvelope);
    const auto large = makeMM8SessionSchema(GameTitle::MM8, false, false, false, false, true);
    EXPECT_EQ(static_cast<unsigned char>(large.str()[12]), 33);
    const auto features = readMM8SessionSchema(large, GameTitle::MM8);
    EXPECT_TRUE(features.requiresFork);
    EXPECT_TRUE(features.requiresLargeEnvelope);
    EXPECT_FALSE(features.requiresExtendedRoster || features.requiresSpriteCarrier || features.requiresClassForms || features.requiresAppearances);
    std::string unknown(large.str());
    unknown[13] = 1; // Bit8 is the next unknown capability. Bits6/7 own collection/storage.
    EXPECT_THROW(readMM8SessionSchema(Blob::view(unknown), GameTitle::MM8), Exception);
}

static MM8SaveEnvelope schemaPacketWithEntryCount(size_t count, bool fork, bool schema, bool largeCapability) {
    const auto base = schemaPacket();
    std::vector<MM8SaveEnvelopeFile> files;
    for (const auto &entry : base.entries())
        files.push_back({entry.name, base.read(entry.name)});
    if (fork)
        files.push_back({"ec8fork.bin", Blob::fromString("fork payload has separate semantic validation")});
    if (schema)
        files.push_back({"ec8session.bin", makeMM8SessionSchema(GameTitle::MM8, false, false, false, false, largeCapability)});
    while (files.size() < count)
        files.push_back({"x" + std::to_string(files.size()) + ".bin", Blob::fromString("opaque")});
    MM8SaveEnvelope result;
    buildMM8SaveEnvelope(files, &result, MM8SaveOutputPolicy::PORT_SESSION);
    return result;
}

UNIT_TEST(MM8SessionSchema, LargeEnvelopeCountAndRequiredCapabilityMustAppearTogetherBeforeAdmission) {
    const auto nativeLimit = schemaPacketWithEntryCount(300, true, true, false);
    EXPECT_EQ(nativeLimit.entries().size(), 300);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(nativeLimit).requiresLargeEnvelope);
    const auto large = schemaPacketWithEntryCount(301, true, true, true);
    EXPECT_EQ(large.entries().size(), 301);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(large).requiresLargeEnvelope);
    EXPECT_THROW(readMM8SessionOwnerFeatures(schemaPacketWithEntryCount(301, true, true, false)), Exception);
    EXPECT_THROW(readMM8SessionOwnerFeatures(schemaPacketWithEntryCount(300, true, true, true)), Exception);
    EXPECT_THROW(readMM8SessionOwnerFeatures(schemaPacketWithEntryCount(301, false, false, false)), Exception);
    EXPECT_THROW(readMM8SessionOwnerFeatures(schemaPacketWithEntryCount(301, true, false, false)), Exception);
    EXPECT_THROW(readMM8SessionOwnerFeatures(schemaPacketWithEntryCount(301, false, true, true)), Exception);
}

UNIT_TEST(MM8SessionSchema, CollectionAndStorageDeclareIndependentRequiredCapabilities) {
    const auto collection = makeMM8SessionSchema(GameTitle::MM8, false, false, false, false, false, true, false);
    const auto storage = makeMM8SessionSchema(GameTitle::MM8, false, false, false, false, false, false, true);
    EXPECT_EQ(static_cast<unsigned char>(collection.str()[12]), 65);
    EXPECT_EQ(static_cast<unsigned char>(storage.str()[12]), 129);
    const auto left = readMM8SessionSchema(collection, GameTitle::MM8);
    EXPECT_TRUE(left.requiresCollection);
    EXPECT_FALSE(left.requiresStorage);
    const auto right = readMM8SessionSchema(storage, GameTitle::MM8);
    EXPECT_FALSE(right.requiresCollection);
    EXPECT_TRUE(right.requiresStorage);
    auto future = std::string(collection.str());
    future[13] = 1;
    EXPECT_THROW(readMM8SessionSchema(Blob::view(future), GameTitle::MM8), Exception);
}
