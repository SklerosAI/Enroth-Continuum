#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8MapNotes.h"
#include "Utility/Exception.h"

namespace {
std::vector<uint8_t> nativeNotes(int32_t count = 0) {
    std::vector<uint8_t> bytes(mm8::MapNotes::kSize);
    memcpy(bytes.data() + mm8::MapNotes::kCapacity * mm8::MapNotes::kRecordSize, &count, sizeof(count));
    return bytes;
}
} // namespace

UNIT_TEST(MM8MapNotes, NativeMutationKeepsIndependentCountPaddingIdsAndUntouchedTextTail) {
    auto bytes = nativeNotes(17); // Explicit independent-count fixture, not an inferred active-record count.
    bytes[1] = 0xAB;
    bytes[304] = 77;
    bytes[20] = 0xCD;
    mm8::MapNotes notes(bytes);
    const auto first = notes.add("hello", -123, 456);
    ASSERT_EQ(first, 0);
    EXPECT_EQ(notes.count(), 18);
    EXPECT_EQ(notes.bytes()[1], 0xAB);
    EXPECT_EQ(notes.bytes()[20], 0xCD);
    EXPECT_EQ(notes.at(0).id, 77);
    EXPECT_EQ(notes.at(0).x, -123);
    EXPECT_EQ(notes.at(0).y, 456);
    EXPECT_TRUE(notes.containsId(77));
    EXPECT_TRUE(notes.edit(0, "x"));
    EXPECT_EQ(notes.count(), 18);
    EXPECT_EQ(notes.at(0).text, "x");
    EXPECT_EQ(notes.bytes()[8], 'l'); // Native strcpy leaves the old tail behind its new NUL.
    EXPECT_EQ(notes.at(0).id, 77);
    EXPECT_TRUE(notes.remove(0));
    EXPECT_EQ(notes.count(), 17);
    EXPECT_EQ(notes.bytes()[1], 0xAB);
    EXPECT_EQ(notes.at(0).x, std::numeric_limits<int16_t>::max());
    EXPECT_EQ(notes.at(0).y, std::numeric_limits<int16_t>::max());
    EXPECT_EQ(notes.at(0).id, 0);
    EXPECT_TRUE(notes.at(0).text.empty());
    const auto cleared = notes.bytes();
    EXPECT_FALSE(notes.remove(0));
    EXPECT_EQ(notes.bytes(), cleared);
    EXPECT_EQ(notes.add("authored", 1, 2, -7), 0);
    EXPECT_TRUE(notes.containsId(-7));
    EXPECT_FALSE(notes.containsId(77));
}

UNIT_TEST(MM8MapNotes, BoundedWritesRefuseWithoutNormalizingRawOwners) {
    auto bytes = nativeNotes();
    bytes[99 * mm8::MapNotes::kRecordSize] = 254; // Native active means nonzero, not just one.
    bytes[99 * mm8::MapNotes::kRecordSize + 304] = 29;
    mm8::MapNotes notes(bytes);
    EXPECT_EQ(notes.bytes(), bytes);
    EXPECT_TRUE(notes.containsId(29));
    EXPECT_FALSE(notes.containsId(65565));
    EXPECT_FALSE(notes.add(std::string(298, 'a'), 0, 0));
    EXPECT_FALSE(notes.add(std::string("a\0b", 3), 0, 0));
    EXPECT_FALSE(notes.add("outside", 32768, 0));
    EXPECT_FALSE(notes.remove(99)); // Guard an inconsistent zero count before arithmetic, do not silently repair it.
    EXPECT_EQ(notes.bytes(), bytes);
    EXPECT_EQ(notes.add(std::string(297, 'b'), -32768, 32767), 0);
    EXPECT_EQ(notes.at(0).text.size(), 297);
    const auto before = notes.bytes();
    EXPECT_FALSE(notes.edit(100, "wrong"));
    EXPECT_FALSE(notes.edit(1, "inactive"));
    EXPECT_FALSE(notes.edit(0, std::string(298, 'c')));
    EXPECT_EQ(notes.bytes(), before);
    mm8::MapNotes full(nativeNotes(100));
    EXPECT_FALSE(full.add("full", 0, 0));
    EXPECT_EQ(full.count(), 100);
    EXPECT_THROW(mm8::MapNotes(std::array<uint8_t, 5>()), Exception);
}

UNIT_TEST(MM8MapNotes, NativeMapCoordinatesKeepSignedFixedPointDrawingAndTruncatedInputSeparate) {
    EXPECT_EQ(mm8::effectiveMapNoteZoom(384, true), 350);
    EXPECT_EQ(mm8::effectiveMapNoteZoom(768, true), 680);
    EXPECT_EQ(mm8::effectiveMapNoteZoom(384, false), 384);
    EXPECT_EQ(mm8::effectiveMapNoteZoom(1536, true), 1536);
    EXPECT_EQ(mm8::mapNoteToScreen(100, -200, 100, -200, 384, true), (mm8::MapNotePoint{283, 260}));
    EXPECT_EQ(mm8::mapNoteToScreen(99, -201, 100, -200, 384, true), (mm8::MapNotePoint{282, 261}));
    EXPECT_EQ(mm8::mapNoteFromScreen(282, 259, 100, -200, 384, true), (mm8::MapNotePoint{-87, -13}));
    EXPECT_EQ(mm8::mapNoteFromScreen(284, 261, 100, -200, 768, true), (mm8::MapNotePoint{196, -296}));
    EXPECT_THROW(mm8::effectiveMapNoteZoom(0, false), Exception);
}
