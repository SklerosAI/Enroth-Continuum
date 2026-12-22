#include <string>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Library/Image/Pcx.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8SaveThumbnail, NativePcxRoundTripKeepsExactPixelsAndSize) {
    auto image = RgbaImage::solid(Color(19, 37, 71), MM8_SAVE_THUMBNAIL_SIZE);
    image[159][259] = Color(241, 173, 83);
    const Blob bytes = encodeMM8SaveThumbnail(image);
    EXPECT_EQ(pcx::decodeSize(bytes), Sizei(260, 160));
    const auto decoded = decodeMM8SaveThumbnail(bytes);
    ASSERT_EQ(decoded.size(), Sizei(260, 160));
    EXPECT_EQ(decoded[0][0], image[0][0]);
    EXPECT_EQ(decoded[159][259], image[159][259]);
}

UNIT_TEST(MM8SaveThumbnail, RefusesForeignGeometryAndOversizedEncodedDataBeforePixelDecode) {
    EXPECT_THROW(encodeMM8SaveThumbnail(RgbaImage::solid(Color(), 150, 112)), Exception);
    EXPECT_THROW(decodeMM8SaveThumbnail(pcx::encode(RgbaImage::solid(Color(), 220, 100))), Exception);
    auto native = encodeMM8SaveThumbnail(RgbaImage::solid(Color(), 260, 160));
    std::string hugeHeader(native.str());
    hugeHeader[8] = '\xFE';
    hugeHeader[9] = '\x7F'; // width32767; short payload must never trigger a giant image allocation.
    EXPECT_THROW(decodeMM8SaveThumbnail(Blob::fromString(hugeHeader)), Exception);
    EXPECT_THROW(decodeMM8SaveThumbnail(Blob::fromString(std::string(250000, 'x'))), Exception);
}

UNIT_TEST(MM8SaveThumbnail, RefusesTruncatedOrMalformedPixelsWithoutAnImageOwner) {
    EXPECT_THROW(decodeMM8SaveThumbnail(Blob()), Exception);
    EXPECT_THROW(decodeMM8SaveThumbnail(Blob::fromString("not a preview")), Exception);
    const auto native = encodeMM8SaveThumbnail(RgbaImage::solid(Color(), 260, 160));
    EXPECT_THROW(decodeMM8SaveThumbnail(Blob::fromString(std::string(native.str().substr(0, 128)))), Exception);
}

UNIT_TEST(MM8SaveThumbnail, PreviewKeepsTheProportionsOfTheView) {
    // Save screenshots squeezed the whole wide view into the preview, so they looked shrunk horizontally.
    auto view = RgbaImage::uninitialized(640, 338);
    for (int y = 0; y < view.height(); ++y)
        for (int x = 0; x < view.width(); ++x)
            view[y][x] = Color(x & 255, x >> 8 | (y >> 8) << 4, y & 255);
    const auto preview = cropMM8SaveThumbnail(view);
    ASSERT_EQ(preview.size(), MM8_SAVE_THUMBNAIL_SIZE);
    EXPECT_EQ(preview[0][0], view[1][46]); // The middle 549 columns keep the preview's 260 by 160 proportions.
    EXPECT_EQ(preview[80][130], view[170][320]);
    EXPECT_EQ(preview[159][259], view[336][592]);
}
