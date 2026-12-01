#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8SessionHeader.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string headerBytes(const MM8SessionHeader &src) {
    Blob bytes;
    serialize(src, &bytes);
    return std::string(bytes.str());
}

UNIT_TEST(MM8SessionHeader, ArbitraryBackingAndMalformedTextRemainLosslessWithTransactionalSizeChecks) {
    std::string raw(100, 'x');
    for (size_t i = 40; i < raw.size(); i++)
        raw[i] = static_cast<char>(i * 79);
    MM8SessionHeader header;
    deserialize(Blob::fromString(raw), &header);
    EXPECT_THROW(header.title(), Exception);
    EXPECT_THROW(header.mapName(), Exception);
    EXPECT_EQ(headerBytes(header), raw);
    for (size_t size : {0, 99, 101}) {
        EXPECT_THROW(deserialize(Blob::fromString(std::string(size, 'y')), &header), Exception);
        EXPECT_EQ(headerBytes(header), raw);
    }
    MM8SessionHeader uninitialized;
    Blob output = Blob::fromString("unchanged");
    EXPECT_THROW(serialize(uninitialized, &output), Exception);
    EXPECT_EQ(output.str(), "unchanged");
}

UNIT_TEST(MM8SessionHeader, TextEditsUseByteWidthsRetainTailsAndAreAliasSafe) {
    std::string raw(100, static_cast<char>(0xA7));
    raw.replace(0, 9, std::string("oldtitle\0", 9));
    raw.replace(20, 10, std::string("out01.odm\0", 10));
    MM8SessionHeader header;
    deserialize(Blob::fromString(raw), &header);
    EXPECT_EQ(header.title(), "oldtitle");
    EXPECT_EQ(header.mapName(), "out01.odm");
    header.setTitle("new");
    std::string expected = raw;
    expected.replace(0, 4, std::string("new\0", 4));
    EXPECT_EQ(headerBytes(header), expected);
    header.setTitle(header.mapName().substr(2));
    expected.replace(0, 8, std::string("t01.odm\0", 8));
    EXPECT_EQ(headerBytes(header), expected);
    header.setTitle(header.title().substr(2));
    expected.replace(0, 6, std::string("1.odm\0", 6));
    EXPECT_EQ(headerBytes(header), expected);
    std::string byteText(19, static_cast<char>(0xE9));
    header.setMapName(byteText);
    expected.replace(20, 20, byteText + '\0');
    EXPECT_EQ(header.mapName(), byteText);
    EXPECT_EQ(headerBytes(header), expected);
    for (const std::string &invalid : {std::string(20, 'z'), std::string("a\0b", 3)}) {
        EXPECT_THROW(header.setMapName(invalid), Exception);
        EXPECT_THROW(header.setTitle(invalid), Exception);
        EXPECT_EQ(headerBytes(header), expected);
    }
}

UNIT_TEST(MM8SessionHeader, SignedTimeFullWidthIsIsolatedAndFreshUnspecifiedBytesAreExplicitlyZero) {
    auto header = makeFreshMM8SessionHeader("Title", "out01.odm", 0);
    std::string baseline = headerBytes(header);
    for (int64_t ticks : {std::numeric_limits<int64_t>::min(), int64_t(-1), int64_t(0), std::numeric_limits<int64_t>::max()}) {
        header.setPlayingTimeTicks(ticks);
        EXPECT_EQ(header.playingTimeTicks(), ticks);
        std::string expected = baseline;
        for (size_t i = 0; i < 8; i++)
            expected[40 + i] = static_cast<char>(static_cast<uint64_t>(ticks) >> (8 * i));
        EXPECT_EQ(headerBytes(header), expected);
    }
    EXPECT_TRUE(std::ranges::all_of(baseline.substr(48), [](char c) { return c == 0; }));
    EXPECT_EQ(baseline.substr(6, 14), std::string(14, '\0'));
    EXPECT_EQ(baseline.substr(30, 10), std::string(10, '\0'));
    EXPECT_THROW(makeFreshMM8SessionHeader(std::string(20, 'x'), "out01.odm", 0), Exception);
}
