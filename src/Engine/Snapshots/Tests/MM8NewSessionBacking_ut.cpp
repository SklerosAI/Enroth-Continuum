#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8NewSessionBacking.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8PartyHeader sourceHeader() {
    return {25, 192, 200, 160, 176, 37, 25, 384, 90, 5, 0};
}

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

UNIT_TEST(MM8NewSessionBacking, RetainedHeaderAndProvenResetSuffixAreExact) {
    const auto header = sourceHeader();
    const auto record = makeMM8NewSessionBacking(GameTitle::MM8, header);
    EXPECT_EQ(readMM8PartyHeader(record), header);
    EXPECT_EQ(header, sourceHeader());
    EXPECT_EQ(record.rawActiveRosterIndexes(), (std::array<int32_t, 5>{0, -1, -1, -1, -1}));
    EXPECT_EQ(record.rawActiveCount(), 1);
    EXPECT_EQ(record.activeRosterIndexes(), std::vector<int>{0});
    const auto bytes = record.bytes();
    for (size_t i = 44; i < bytes.size(); ++i) {
        const std::byte expected = i >= 375744 && i < 375760 ? std::byte{255} :
                                   i == 375760 ? std::byte{1} : std::byte{0};
        ASSERT_EQ(bytes[i], expected) << i;
    }
}

UNIT_TEST(MM8NewSessionBacking, CurrentAndDefaultDimensionsAreIndependentWithoutPhysicsPolicy) {
    auto header = sourceHeader();
    header.height = INT32_MIN;
    header.defaultHeight = INT32_MAX;
    header.eyeLevel = -11;
    header.defaultEyeLevel = 27;
    header.walkSpeed = 1;
    const auto record = makeMM8NewSessionBacking(GameTitle::MM8, header);
    EXPECT_EQ(readMM8PartyHeader(record), header);
    // Width-safe backing does not assert that extreme dimensions are ready for live physics.
    EXPECT_EQ(record.character(49).bytes()[0], std::byte{0});
}

UNIT_TEST(MM8NewSessionBacking, FactoryDoesNotReinitializeImportedBytesOrInventRosterFields) {
    static_assert(!std::is_default_constructible_v<MM8PartyRecord>);
    std::string original(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < original.size(); ++i)
        original[i] = static_cast<char>((i * 37 + (i >> 8) + 19) & 255);
    const MM8PartyRecord imported(Blob::fromString(original));
    const auto fresh = makeMM8NewSessionBacking(GameTitle::MM8, sourceHeader());
    EXPECT_EQ(bytesOf(imported), original);
    for (int index : {0, 1, 49}) {
        const auto character = fresh.character(index);
        for (std::byte byte : character.bytes())
            ASSERT_EQ(byte, std::byte{0}) << index;
        EXPECT_EQ(character.rosterReceiptBit(), 0); // Table-derived receipts belong to later materialization.
    }
}

UNIT_TEST(MM8NewSessionBacking, ForeignTitlesOpaqueProvenanceAndEveryNarrowingRefuse) {
    const auto original = sourceHeader();
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_THROW(makeMM8NewSessionBacking(title, original), Exception);
    for (auto member : {&MM8PartyHeader::opaqueFirst, &MM8PartyHeader::opaqueLast}) {
        auto bad = original;
        bad.*member = member == &MM8PartyHeader::opaqueFirst ? 24 : 1;
        EXPECT_THROW(makeMM8NewSessionBacking(GameTitle::MM8, bad), Exception);
    }
    const std::array<int64_t MM8PartyHeader::*, 9> members = {
        &MM8PartyHeader::height, &MM8PartyHeader::defaultHeight, &MM8PartyHeader::eyeLevel, &MM8PartyHeader::defaultEyeLevel,
        &MM8PartyHeader::radius, &MM8PartyHeader::yawGranularity, &MM8PartyHeader::walkSpeed,
        &MM8PartyHeader::yawRotationSpeed, &MM8PartyHeader::jumpStrength,
    };
    for (auto member : members) {
        for (int64_t invalid : {int64_t(INT32_MIN) - 1, int64_t(INT32_MAX) + 1}) {
            auto bad = original;
            bad.*member = invalid;
            EXPECT_THROW(makeMM8NewSessionBacking(GameTitle::MM8, bad), Exception);
            EXPECT_EQ(original, sourceHeader());
        }
    }
}
