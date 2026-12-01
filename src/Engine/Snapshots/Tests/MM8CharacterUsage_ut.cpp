#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8CharacterRecord recordOf(std::string bytes) {
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

UNIT_TEST(MM8CharacterUsage, ArbitraryRawReceiptsAndUnsignedCounterBitsRoundTrip) {
    for (int seed = 0; seed < 16; ++seed) {
        std::string bytes(MM8CharacterRecord::byteSize, '\0');
        for (size_t index = 0; index < bytes.size(); ++index)
            bytes[index] = static_cast<char>((index * 73 + seed * 19) & 255);
        auto record = recordOf(bytes);
        const auto fields = readMM8CharacterUsage(record);
        replaceMM8CharacterUsage(fields, &record);
        EXPECT_EQ(bytesOf(record), bytes);
    }
    auto record = recordOf(std::string(MM8CharacterRecord::byteSize, '\xA5'));
    MM8CharacterUsage fields;
    fields.pureStatPotionUsed = {0, 1, 2, UINT32_MAX, 0x80000000, 0x01020304, 0xAABBCCDD};
    fields.divineInterventionCasts = 255;
    fields.armageddonCasts = 128;
    replaceMM8CharacterUsage(fields, &record);
    EXPECT_EQ(readMM8CharacterUsage(record), fields);
    std::string expected(MM8CharacterRecord::byteSize, '\xA5');
    for (size_t index = 0; index < 7; ++index)
        for (size_t byte = 0; byte < 4; ++byte)
            expected[0x48C + 4 * index + byte] = static_cast<char>((fields.pureStatPotionUsed[index] >> (8 * byte)) & 255);
    expected[0x1D24] = static_cast<char>(255);
    expected[0x1D25] = static_cast<char>(128);
    EXPECT_EQ(bytesOf(record), expected); // Includes both neighboring reset-tail bytes1D26/27.
}

UNIT_TEST(MM8CharacterUsage, EveryPotionReceiptMapsItsOwnAttributeWithoutConsumingOrResettingAnything) {
    constexpr std::array<Attribute, 7> attributes = {
        ATTRIBUTE_LUCK, ATTRIBUTE_SPEED, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_ENDURANCE,
        ATTRIBUTE_PERSONALITY, ATTRIBUTE_ACCURACY, ATTRIBUTE_MIGHT
    };
    for (size_t used = 0; used < attributes.size(); ++used) {
        Character runtime;
        runtime.health = 71;
        runtime.uNumFireSpikeCasts = 13;
        for (Attribute attribute : attributes)
            runtime._stats[attribute] = 100 + std::to_underlying(attribute);
        MM8CharacterUsage fields;
        fields.pureStatPotionUsed[used] = 1;
        fields.divineInterventionCasts = 7; // Persistence is not limited by the spell's normal daily eligibility cap.
        fields.armageddonCasts = 8;
        applyMM8CharacterUsage(fields, &runtime);
        for (size_t index = 0; index < attributes.size(); ++index) {
            EXPECT_EQ(runtime._pureStatPotionUsed[attributes[index]], index == used);
            EXPECT_EQ(runtime._stats[attributes[index]], 100 + std::to_underlying(attributes[index]));
        }
        EXPECT_EQ(runtime.health, 71);
        EXPECT_EQ(runtime.uNumFireSpikeCasts, 13);
        EXPECT_EQ(captureMM8CharacterUsage(runtime), fields);
    }
}

UNIT_TEST(MM8CharacterUsage, LateNoncanonicalFlagsAndUnrepresentableCountersRefuseBeforePublication) {
    Character runtime;
    runtime.health = 19;
    runtime._pureStatPotionUsed[ATTRIBUTE_LUCK] = true;
    runtime.uNumDivineInterventionCastsThisDay = 5;
    const auto before = captureMM8CharacterUsage(runtime);
    for (size_t index = 0; index < 7; ++index) {
        MM8CharacterUsage invalid;
        invalid.pureStatPotionUsed[index] = index == 6 ? UINT32_MAX : 2;
        EXPECT_THROW(applyMM8CharacterUsage(invalid, &runtime), Exception);
        EXPECT_EQ(captureMM8CharacterUsage(runtime), before);
        EXPECT_EQ(runtime.health, 19);
    }
    if constexpr (std::numeric_limits<char>::max() < 255) {
        for (bool armageddon : {false, true}) {
            MM8CharacterUsage invalid;
            if (armageddon)
                invalid.armageddonCasts = 255;
            else
                invalid.divineInterventionCasts = 128;
            EXPECT_THROW(applyMM8CharacterUsage(invalid, &runtime), Exception);
            EXPECT_EQ(captureMM8CharacterUsage(runtime), before);
        }
    }
}

UNIT_TEST(MM8CharacterUsage, CounterCharBoundariesAreCheckedWithoutNormalizingNativeBytes) {
    Character runtime;
    for (int value : {0, 1, 3, 4, static_cast<int>(std::numeric_limits<char>::max())}) {
        MM8CharacterUsage fields;
        fields.divineInterventionCasts = value;
        fields.armageddonCasts = value;
        applyMM8CharacterUsage(fields, &runtime);
        EXPECT_EQ(captureMM8CharacterUsage(runtime), fields);
    }
    if constexpr (std::numeric_limits<char>::is_signed) {
        runtime.uNumDivineInterventionCastsThisDay = -1;
        EXPECT_THROW(captureMM8CharacterUsage(runtime), Exception);
        runtime.uNumDivineInterventionCastsThisDay = 0;
        runtime.uNumArmageddonCasts = -1;
        EXPECT_THROW(captureMM8CharacterUsage(runtime), Exception);
    }
}
