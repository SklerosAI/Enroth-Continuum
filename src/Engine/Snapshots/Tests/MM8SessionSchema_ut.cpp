#include <string>
#include <array>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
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
        invalid[offset] ^= offset == 12 ? 4 : 2;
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
    for (unsigned char flags : {0, 2, 4, 7, 255}) {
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
