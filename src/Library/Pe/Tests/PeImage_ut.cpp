#include <string>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Library/Pe/PeImage.h"

#include "Utility/Exception.h"

UNIT_TEST(PeImage, ReadsByVirtualAddress) {
    // A section maps its virtual addresses onto the file. Bytes past the file data exist only at runtime.
    std::string data = "\x01\xFF\x34\x12" "abc";
    data.push_back('\0');
    PeImage image(makeSyntheticPe(0x38A317B0, 0x10000, 0x4F2000, Blob::fromString(data), 0x100));

    EXPECT_EQ(image.timestamp(), 0x38A317B0);
    EXPECT_EQ(image.imageSize(), 0x10000);
    EXPECT_EQ(image.u8(0x4F2000), 1);
    EXPECT_EQ(image.i8(0x4F2001), -1);
    EXPECT_EQ(image.i16(0x4F2002), 0x1234);
    EXPECT_EQ(image.string(0x4F2004), "abc");
    EXPECT_EQ(image.string(0x4F2010), std::nullopt);
    EXPECT_THROW((void) image.u8(0x4F2010), Exception);
    EXPECT_THROW((void) image.u32(0x4F2006), Exception);
}

UNIT_TEST(PeImage, RejectsOtherFiles) {
    EXPECT_THROW(PeImage(Blob::fromString("MZ")), Exception);
    EXPECT_THROW(PeImage(Blob::fromString(std::string(0x200, '\0'))), Exception);
}
