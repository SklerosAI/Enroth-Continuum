#include <array>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Renderer/WorldTextureArray.h"

UNIT_TEST(WorldTextureArray, SplitsFullSizesAndReportsExhaustion) {
    // Model faces drew water after their bitmap sizes or layer counts exhausted an array.
    std::array<unsigned int, 4> widths = {128, 256, 0, 0};
    std::array<unsigned int, 4> heights = {128, 128, 0, 0};
    std::array<unsigned int, 4> layers = {7, 10, 0, 0};
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 128, 128), 0);
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), 1);
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 128, 256), 2);
    layers[1] = world_texture::ARRAY_LAYER_CAPACITY;
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), 2);
    widths[2] = 256;
    heights[2] = 128;
    layers[2] = 1;
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), 2);
    widths[3] = 64;
    heights[3] = 64;
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 32, 32), -1);
    layers[2] = world_texture::ARRAY_LAYER_CAPACITY;
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), -1);
}

UNIT_TEST(WorldTextureArray, ReusesMatchingSizeBeforeUnusedArray) {
    std::array<unsigned int, 3> widths = {128, 0, 256};
    std::array<unsigned int, 3> heights = {128, 0, 128};
    std::array<unsigned int, 3> layers = {7, 0, 255};
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), 2);
    layers[2]++;
    EXPECT_EQ(world_texture::findArrayForLayer(widths, heights, layers, 256, 128), 1);
}
