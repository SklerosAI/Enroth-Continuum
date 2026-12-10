#pragma once

#include <cassert>
#include <cstddef>
#include <span>

namespace world_texture {

inline constexpr int ARRAY_LAYER_CAPACITY = 256; // Face texture slots encode a layer in eight bits.

/**
 * @param widths                        Widths of allocated arrays, zero for unused arrays.
 * @param heights                       Heights of allocated arrays.
 * @param layers                        Assigned layer counts.
 * @param width                         Bitmap width.
 * @param height                        Bitmap height.
 * @return                              An array of the same size with a free layer, otherwise an unused array, or -1.
 */
constexpr int findArrayForLayer(std::span<const unsigned int> widths, std::span<const unsigned int> heights,
                                std::span<const unsigned int> layers, int width, int height) {
    assert(widths.size() == heights.size() && widths.size() == layers.size());
    for (size_t i = 0; i < widths.size(); i++)
        if (static_cast<int>(widths[i]) == width && static_cast<int>(heights[i]) == height && layers[i] < ARRAY_LAYER_CAPACITY)
            return static_cast<int>(i);
    for (size_t i = 0; i < widths.size(); i++)
        if (widths[i] == 0)
            return static_cast<int>(i);
    return -1;
}

} // namespace world_texture
