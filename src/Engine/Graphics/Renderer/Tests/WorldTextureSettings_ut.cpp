#include <array>
#include <cstdint>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Renderer/WorldTextureSettings.h"

UNIT_TEST(WorldTextureSettings, AnisotropyClampsToOneThroughSixteen) {
    EXPECT_EQ(world_texture::validateAnisotropy(-4), 1);
    EXPECT_EQ(world_texture::validateAnisotropy(0), 1);
    EXPECT_EQ(world_texture::validateAnisotropy(1), 1);
    EXPECT_EQ(world_texture::validateAnisotropy(8), 8);
    EXPECT_EQ(world_texture::validateAnisotropy(16), 16);
    EXPECT_EQ(world_texture::validateAnisotropy(17), 16);
    EXPECT_EQ(world_texture::validateAnisotropy(1000), 16);
}

UNIT_TEST(WorldTextureSettings, EffectiveAnisotropyNeedsMipmapsAndSupportAndRespectsTheDevice) {
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(16, true, true, 16.0f), 16.0f);
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(16, true, true, 8.0f), 8.0f); // min(request, device max)
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(4, true, true, 16.0f), 4.0f);
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(64, true, true, 32.0f), 16.0f); // Request validated first.
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(16, false, true, 16.0f), 1.0f); // No mipmaps.
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(16, true, false, 16.0f), 1.0f); // No extension.
    EXPECT_FLOAT_EQ(world_texture::effectiveAnisotropy(16, true, true, 0.0f), 1.0f); // Bogus device report.
}

UNIT_TEST(WorldTextureSettings, ScaleAcceptsOnlyPowersOfTwoUpToEight) {
    for (int scale : {1, 2, 4, 8})
        EXPECT_EQ(world_texture::validateScale(scale), scale);
    for (int scale : {-4, 0, 3, 5, 6, 7, 9, 16})
        EXPECT_EQ(world_texture::validateScale(scale), 1) << scale;
}

UNIT_TEST(WorldTextureSettings, ScaledPackKeepsOriginalUvRepeat) {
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

UNIT_TEST(WorldTextureSettings, CompressionNeedsSupportAlignmentAndAMinimumExtent) {
    EXPECT_TRUE(world_texture::shouldCompress(true, true, 256, 256));
    EXPECT_TRUE(world_texture::shouldCompress(true, true, 512, 256));
    EXPECT_FALSE(world_texture::shouldCompress(false, true, 512, 512)); // Disabled.
    EXPECT_FALSE(world_texture::shouldCompress(true, false, 512, 512)); // GLES or no S3TC.
    EXPECT_FALSE(world_texture::shouldCompress(true, true, 128, 128)); // Native sizes stay lossless.
    EXPECT_FALSE(world_texture::shouldCompress(true, true, 512, 128));
    EXPECT_FALSE(world_texture::shouldCompress(true, true, 258, 256)); // Not a whole number of 4x4 blocks.
    EXPECT_FALSE(world_texture::shouldCompress(true, true, 256, 262));
}

UNIT_TEST(WorldTextureSettings, PremultipliedLandKeepsOpaqueTexelsAndClearsTransparentColor) {
    // Bitmap decoding gives a transparent texel its opaque neighbors' average or black, always with alpha 0.
    std::array<Color, 4> pixels = {Color(10, 20, 30, 255), Color(200, 100, 50, 0), Color(0, 0, 0, 0), Color(255, 255, 255, 128)};
    EXPECT_TRUE(world_texture::premultiplyLandLayer(pixels));
    EXPECT_EQ(pixels[0], Color(10, 20, 30, 255));
    EXPECT_EQ(pixels[1], Color(0, 0, 0, 0));
    EXPECT_EQ(pixels[2], Color(0, 0, 0, 0));
    EXPECT_EQ(pixels[3], Color(128, 128, 128, 128));

    std::array<Color, 2> opaque = {Color(1, 2, 3, 255), Color(4, 5, 6, 255)};
    EXPECT_FALSE(world_texture::premultiplyLandLayer(opaque));
    EXPECT_EQ(opaque[0], Color(1, 2, 3, 255));
    EXPECT_EQ(opaque[1], Color(4, 5, 6, 255));
}

UNIT_TEST(WorldTextureSettings, PremultipliedShoreFiltersWithoutDarkening) {
    // A 2x2 box filter over a shore edge, as one mip level step does: two opaque land texels, one transparent texel
    // that bitmap decoding colored with its land neighbors and one transparent interior texel left black.
    std::array<Color, 4> texels = {Color(100, 150, 50, 255), Color(100, 150, 50, 255),
                                   Color(100, 150, 50, 0), Color(0, 0, 0, 0)};
    const float water = 0.25f;

    auto average = [](const std::array<Color, 4> &values, auto channel) {
        float sum = 0;
        for (const Color &value : values)
            sum += channel(value) / 255.0f;
        return sum / values.size();
    };
    auto green = [](const Color &color) { return color.g; };
    auto alpha = [](const Color &color) { return color.a; };

    // Straight alpha: the black interior texel darkens the land, and the hard a == 0 test shows it unblended.
    const float straightLand = average(texels, green);
    EXPECT_LT(straightLand, 150 / 255.0f * 0.9f);

    world_texture::premultiplyLandLayer(texels);
    const float coverage = average(texels, alpha);
    const float composite = average(texels, green) + (1.0f - coverage) * water;
    EXPECT_FLOAT_EQ(coverage, 0.5f);
    EXPECT_NEAR(composite, 0.5f * 150 / 255.0f + 0.5f * water, 1e-6f); // Exact coverage-weighted blend.
}
