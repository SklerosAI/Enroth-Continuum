#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

#include "Library/Color/Color.h"

/**
 * Title-neutral rules for the world texture arrays (terrain, outdoor models and indoor faces). Kept free of GL so the
 * policy can be unit tested. See `docs/renderer-settings.md`.
 */
namespace world_texture {

inline constexpr int MAX_ANISOTROPY = 16;

/** Smallest array width and height that may use lossy block compression. Native 128px and smaller stay exact. */
inline constexpr int MIN_COMPRESSED_EXTENT = 256;

/**
 * @param requested                     Configured anisotropy.
 * @return                              `requested` clamped to 1..16.
 */
constexpr int validateAnisotropy(int requested) {
    return std::clamp(requested, 1, MAX_ANISOTROPY);
}

/**
 * @param scale                         Configured world texture scale.
 * @return                              `scale` if it is 1, 2, 4 or 8, otherwise 1.
 */
constexpr int validateScale(int scale) {
    return scale == 1 || scale == 2 || scale == 4 || scale == 8 ? scale : 1;
}

/**
 * Logical size of a world material, in the texel units the original map UVs use. A complete bitmap pack drawn at
 * `scale` times the native resolution keeps the original repeat when its UVs are divided by the logical size.
 *
 * @param actual                        Bitmap width or height in pixels.
 * @param scale                         Configured world texture scale, validated here.
 * @return                              `actual / scale`.
 */
constexpr float logicalExtent(int actual, int scale) {
    return static_cast<float>(actual) / static_cast<float>(validateScale(scale));
}

/**
 * @return                              Whether `actual` divides evenly by the validated `scale`, so the logical size
 *                                      is a whole number of original texels.
 */
constexpr bool isWholeLogicalExtent(int actual, int scale) {
    return actual > 0 && actual % validateScale(scale) == 0;
}

/**
 * @param requested                     Configured anisotropy, validated here.
 * @param mipmapped                     Whether the array has a complete mip chain and samples it.
 * @param supported                     Whether an EXT or ARB anisotropic filtering extension is present.
 * @param deviceMax                     `GL_MAX_TEXTURE_MAX_ANISOTROPY` of the device.
 * @return                              Anisotropy to set on the array. 1 without mipmaps or without support.
 */
constexpr float effectiveAnisotropy(int requested, bool mipmapped, bool supported, float deviceMax) {
    if (!mipmapped || !supported)
        return 1.0f;
    return std::clamp(std::min(static_cast<float>(validateAnisotropy(requested)), deviceMax), 1.0f,
                      static_cast<float>(MAX_ANISOTROPY));
}

/**
 * @param enabled                       Configured `compress_world_textures`.
 * @param s3tcAvailable                 Desktop GL with `GL_EXT_texture_compression_s3tc`. Always false on GLES.
 * @param width                         Array width.
 * @param height                        Array height.
 * @return                              Whether to try DXT5 storage for the array.
 */
constexpr bool shouldCompress(bool enabled, bool s3tcAvailable, int width, int height) {
    return enabled && s3tcAvailable && width >= MIN_COMPRESSED_EXTENT && height >= MIN_COMPRESSED_EXTENT &&
           width % 4 == 0 && height % 4 == 0;
}

/**
 * Converts a terrain land layer to premultiplied alpha in place. Bitmap decoding gives fully transparent texels the
 * average color of their opaque neighbors, or black when they have none. Mipmaps average those colors into the land,
 * which darkens shorelines at a distance. Premultiplied layers filter to `land * coverage`, which the terrain shader
 * composites over the liquid. Opaque texels are unchanged.
 *
 * @param pixels                        Layer pixels, straight alpha.
 * @return                              Whether any texel changed.
 */
inline bool premultiplyLandLayer(std::span<Color> pixels) {
    bool changed = false;
    for (Color &pixel : pixels) {
        if (pixel.a == 255)
            continue;
        const Color premultiplied(static_cast<uint8_t>((pixel.r * pixel.a + 127) / 255),
                                  static_cast<uint8_t>((pixel.g * pixel.a + 127) / 255),
                                  static_cast<uint8_t>((pixel.b * pixel.a + 127) / 255), pixel.a);
        changed |= premultiplied != pixel;
        pixel = premultiplied;
    }
    return changed;
}

} // namespace world_texture
