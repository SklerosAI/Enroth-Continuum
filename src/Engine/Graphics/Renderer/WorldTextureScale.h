#pragma once

namespace world_texture {

/** Valid resolution multiples for complete artwork packs. Invalid configuration values retain native sizing. */
constexpr int validateScale(int scale) {
    return scale == 1 || scale == 2 || scale == 4 || scale == 8 ? scale : 1;
}

/** Original map UVs address logical texels, independent of the replacement bitmap's pixel resolution. */
constexpr float logicalExtent(int actual, int scale) {
    return static_cast<float>(actual) / static_cast<float>(validateScale(scale));
}

/** A complete replacement bitmap must contain a whole number of original texels. */
constexpr bool isWholeLogicalExtent(int actual, int scale) {
    return actual > 0 && actual % validateScale(scale) == 0;
}

} // namespace world_texture
