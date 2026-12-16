#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Renderer/WorldTextureScale.h"

UNIT_TEST(WorldTextureScale, ScaleAcceptsOnlyPowersOfTwoUpToEight) {
    for (int scale : {1, 2, 4, 8})
        EXPECT_EQ(world_texture::validateScale(scale), scale);
    for (int scale : {-4, 0, 3, 5, 6, 7, 9, 16})
        EXPECT_EQ(world_texture::validateScale(scale), 1) << scale;
}

UNIT_TEST(WorldTextureScale, ScaledPackKeepsOriginalUvRepeat) {
    // The world shaders compute uv / logical size, where map UVs are in original texels. A 4x pack must sample the
    // same normalized coordinate as the original bitmap at every map UV, including door alignment offsets.
    constexpr int nativeWidth = 128;
    constexpr int nativeHeight = 64;
    for (int scale : {1, 2, 4, 8}) {
        const int packWidth = nativeWidth * scale;
        const int packHeight = nativeHeight * scale;
        EXPECT_FLOAT_EQ(world_texture::logicalExtent(packWidth, scale), static_cast<float>(nativeWidth));
        EXPECT_FLOAT_EQ(world_texture::logicalExtent(packHeight, scale), static_cast<float>(nativeHeight));
        EXPECT_TRUE(world_texture::isWholeLogicalExtent(packWidth, scale));
        for (float u : {-300.0f, -1.0f, 0.0f, 37.0f, 128.0f, 1000.0f}) {
            EXPECT_FLOAT_EQ(u / world_texture::logicalExtent(packWidth, scale), u / nativeWidth) << scale << " " << u;
            EXPECT_FLOAT_EQ(u / world_texture::logicalExtent(packHeight, scale), u / nativeHeight) << scale << " " << u;
        }
    }

    // Scale 1 leaves pre-scaled pilot UVs and native bitmaps alone.
    EXPECT_FLOAT_EQ(world_texture::logicalExtent(512, 1), 512.0f);
    // An invalid scale is treated as 1, never as a divisor of zero or an odd factor.
    EXPECT_FLOAT_EQ(world_texture::logicalExtent(512, 3), 512.0f);
    EXPECT_FLOAT_EQ(world_texture::logicalExtent(512, 0), 512.0f);
    // Native bitmaps left in a 4x pack are detectable.
    EXPECT_FALSE(world_texture::isWholeLogicalExtent(126, 4));
    EXPECT_FALSE(world_texture::isWholeLogicalExtent(0, 4));
}
