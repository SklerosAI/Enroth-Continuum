#include "MM8SaveThumbnail.h"

#include "Library/Image/Pcx.h"
#include "Utility/Exception.h"

RgbaImage decodeMM8SaveThumbnail(const Blob &bytes) {
    // Three 8-bit planes, worst-case two RLE bytes per pixel, plus the fixed 128-byte PCX header.
    constexpr size_t maximumBytes = 128 + 6 * MM8_SAVE_THUMBNAIL_SIZE.w * MM8_SAVE_THUMBNAIL_SIZE.h;
    if (bytes.size() > maximumBytes || pcx::decodeSize(bytes) != MM8_SAVE_THUMBNAIL_SIZE)
        throw Exception("Unsupported MM8 save preview dimensions or encoded size");
    return pcx::decode(bytes);
}

Blob encodeMM8SaveThumbnail(RgbaImageView image) {
    if (image.size() != MM8_SAVE_THUMBNAIL_SIZE)
        throw Exception("MM8 save preview requires the native 260x160 viewport image");
    return pcx::encode(image);
}
