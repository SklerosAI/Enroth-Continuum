#include "MM8SaveThumbnail.h"

#include <cmath>

#include "Library/Image/Pcx.h"
#include "Utility/Exception.h"

RgbaImage decodeMM8SaveThumbnail(const Blob &bytes) {
    // Three 8-bit planes, worst-case two RLE bytes per pixel, plus the fixed 128-byte PCX header.
    constexpr size_t maximumBytes = 128 + 6 * MM8_SAVE_THUMBNAIL_SIZE.w * MM8_SAVE_THUMBNAIL_SIZE.h;
    if (bytes.size() > maximumBytes || pcx::decodeSize(bytes) != MM8_SAVE_THUMBNAIL_SIZE)
        throw Exception("Unsupported MM8 save preview dimensions or encoded size");
    return pcx::decode(bytes);
}

RgbaImage cropMM8SaveThumbnail(RgbaImageView view) {
    const Sizei target = MM8_SAVE_THUMBNAIL_SIZE;
    int x = 0, y = 0, w = view.width(), h = view.height();
    if (target.w * h >= target.h * w) {
        h = static_cast<int>(std::lround(static_cast<double>(target.h) * w / target.w));
        y = (view.height() - h) / 2;
    } else {
        w = static_cast<int>(std::lround(static_cast<double>(target.w) * h / target.h));
        x = (view.width() - w) / 2;
    }
    RgbaImage result = RgbaImage::uninitialized(target);
    for (int ty = 0; ty < target.h; ++ty)
        for (int tx = 0; tx < target.w; ++tx)
            result[ty][tx] = view[y + (2 * ty + 1) * h / (2 * target.h)][x + (2 * tx + 1) * w / (2 * target.w)];
    return result;
}

Blob encodeMM8SaveThumbnail(RgbaImageView image) {
    if (image.size() != MM8_SAVE_THUMBNAIL_SIZE)
        throw Exception("MM8 save preview requires the native 260x160 viewport image");
    return pcx::encode(image);
}
