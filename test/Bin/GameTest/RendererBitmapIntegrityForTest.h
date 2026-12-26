#pragma once

#include <glad/gl.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/WorldTextureSettings.h"

#include "Library/Color/Color.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Format.h"

/**
 * Test-only access to private `OpenGLRenderer` members, befriended in OpenGLRenderer.h. Only the hidden real-GPU game
 * tests use it. Nothing here changes how the renderer builds or stores textures.
 */
struct OpenGLRendererTestAccess {
    /**
     * Builds the array bound to `GL_TEXTURE_2D_ARRAY` on the active unit through the production world array builder,
     * following the current `compress_world_textures`, `world_texture_mipmaps` and `world_texture_anisotropy`.
     *
     * @param gl                        Renderer that builds the array.
     * @param width                     Layer width in pixels.
     * @param height                    Layer height in pixels.
     * @param repeat                    Whether the array repeats instead of clamping texture coordinates.
     * @param layers                    RGBA8 layers of `width` x `height`, uploaded as layers 0, 1, ...
     */
    static void buildWorldTextureArray(OpenGLRenderer &gl, int width, int height, bool repeat,
                                       std::span<const std::vector<Color>> layers) {
        std::vector<OpenGLRenderer::WorldTextureLayer> uploads;
        for (size_t i = 0; i < layers.size(); i++)
            uploads.push_back({.layer = static_cast<int>(i), .pixels = layers[i].data()});
        gl.buildWorldTextureArray(width, height, static_cast<int>(layers.size()), repeat, uploads);
    }

    /** Whether DXT5 storage is available, probed once at initialization. */
    static bool supportsS3tc(const OpenGLRenderer &gl) {
        return gl._supportsS3tc;
    }

    /**
     * Deletes the textures `DeleteTexture` queued, exactly as `swapBuffers` does after a presented frame. Call only
     * between finished frames, when no render list refers to the queued ids.
     *
     * @return                          Raw GL error of the deletion.
     */
    static GLenum deleteQueuedTextures(OpenGLRenderer &gl) {
        if (gl._texturesForDeletion.empty())
            return GL_NO_ERROR;
        glad_glDeleteTextures(static_cast<GLsizei>(gl._texturesForDeletion.size()), gl._texturesForDeletion.data());
        gl._texturesForDeletion.clear();
        return glad_glGetError();
    }
};

/**
 * Drains pending GL errors through the raw entry point. GLAD's debug pre-call callback silently discards pending
 * errors before every wrapped call, so critical raw calls must be followed by this before any wrapped call.
 *
 * @return                              The first pending error, `GL_NO_ERROR` if there was none.
 */
inline GLenum takeRawGlErrorsForTest() {
    GLenum first = GL_NO_ERROR;
    for (int i = 0; i < 64; i++) { // Bounded: a lost context may report an error on every call.
        const GLenum error = glad_glGetError();
        if (error == GL_NO_ERROR)
            break;
        if (first == GL_NO_ERROR)
            first = error;
    }
    return first;
}

/** One renderer settings profile. The LOD bias is not a setting: world arrays always keep the default of zero. */
struct RendererProfileForTest {
    std::string_view name;
    bool compactSprites = true;
    bool compressWorldTextures = true;
    bool worldMipmaps = true;
    int anisotropy = world_texture::MAX_ANISOTROPY;
    int scale = 1;

    void apply(GameConfig &config) const {
        config.graphics.CompactSprites.setValue(compactSprites);
        config.graphics.CompressWorldTextures.setValue(compressWorldTextures);
        config.graphics.WorldMipmaps.setValue(worldMipmaps);
        config.graphics.WorldTextureAnisotropy.setValue(anisotropy);
        config.graphics.WorldTextureScale.setValue(scale);
    }

    static RendererProfileForTest current(const GameConfig &config, std::string_view name) {
        return {.name = name,
                .compactSprites = config.graphics.CompactSprites.value(),
                .compressWorldTextures = config.graphics.CompressWorldTextures.value(),
                .worldMipmaps = config.graphics.WorldMipmaps.value(),
                .anisotropy = config.graphics.WorldTextureAnisotropy.value(),
                .scale = config.graphics.WorldTextureScale.value()};
    }

    bool sameSettings(const RendererProfileForTest &other) const {
        return compactSprites == other.compactSprites && compressWorldTextures == other.compressWorldTextures &&
               worldMipmaps == other.worldMipmaps && anisotropy == other.anisotropy && scale == other.scale;
    }

    /** @return                         Machine-readable settings, `key=value` pairs separated by `separator`. */
    std::string settingsText(std::string_view separator) const {
        return fmt::format("compact_sprites={}{}compress_world_textures={}{}world_texture_mipmaps={}{}world_texture_anisotropy={}{}"
                           "world_texture_lod_bias=0{}world_texture_scale={}",
                           compactSprites ? 1 : 0, separator, compressWorldTextures ? 1 : 0, separator, worldMipmaps ? 1 : 0,
                           separator, anisotropy, separator, separator, scale);
    }
};

/** Pre-change renderer: RGBA sprites, uncompressed linear world arrays, no mip chain, no anisotropy, native bitmaps. */
inline RendererProfileForTest legacyRendererProfileForTest() {
    return {.name = "legacy", .compactSprites = false, .compressWorldTextures = false, .worldMipmaps = false, .anisotropy = 1, .scale = 1};
}

/** Shipped defaults: compact sprites, eligible DXT5 world arrays, mipmaps, anisotropy 16, native bitmaps. */
inline RendererProfileForTest newRendererProfileForTest() {
    return {.name = "new", .compactSprites = true, .compressWorldTextures = true, .worldMipmaps = true,
            .anisotropy = world_texture::MAX_ANISOTROPY, .scale = 1};
}

enum class BitmapRegionKindForTest {
    OpaqueBlack,
    OpaqueWhite,
    OpaqueDark,
    TransparentBlack,
    TransparentWhite, // White color under zero alpha, must never read back as opaque white.
};

struct BitmapRegionForTest {
    Color color;
    BitmapRegionKindForTest kind = BitmapRegionKindForTest::OpaqueBlack;
};

/** Synthetic layers: square, an eligible compressed size, and quadrants aligned to every checked mip level's blocks. */
inline constexpr int BITMAP_INTEGRITY_SIZE_FOR_TEST = 256;
inline constexpr int BITMAP_INTEGRITY_LAYERS_FOR_TEST = 2;
inline constexpr int BITMAP_INTEGRITY_CHECKED_MIP_LEVELS_FOR_TEST = 4; // Quadrants stay 16x16 at level 3.

/**
 * @param layer                         Layer index.
 * @param quadrant                      0 top left, 1 top right, 2 bottom left, 3 bottom right.
 * @return                              The region's source color and what it must keep. The second layer moves every
 *                                      kind to another quadrant, so a layer or orientation mix-up is caught too.
 */
inline BitmapRegionForTest bitmapIntegrityRegionForTest(int layer, int quadrant) {
    using enum BitmapRegionKindForTest;
    static constexpr std::array<std::array<BitmapRegionForTest, 4>, BITMAP_INTEGRITY_LAYERS_FOR_TEST> regions = {{
        {{{Color(0, 0, 0, 255), OpaqueBlack}, {Color(255, 255, 255, 255), OpaqueWhite},
          {Color(40, 24, 8, 255), OpaqueDark}, {Color(0, 0, 0, 0), TransparentBlack}}},
        {{{Color(255, 255, 255, 0), TransparentWhite}, {Color(16, 48, 24, 255), OpaqueDark},
          {Color(255, 255, 255, 255), OpaqueWhite}, {Color(0, 0, 0, 255), OpaqueBlack}}},
    }};
    return regions[layer][quadrant];
}

inline int bitmapIntegrityQuadrantForTest(int x, int y, int size) {
    return (y >= size / 2 ? 2 : 0) + (x >= size / 2 ? 1 : 0);
}

/** Outcome of one profile's synthetic world array. */
struct BitmapIntegrityResultForTest {
    std::string profile;
    bool built = false;
    bool expectedCompressed = false;
    bool compressed = false;
    GLint internalFormat = 0;
    bool mipmapped = false;
    int levels = 0;
    int checkedLevels = 0;
    int64_t checkedTexels = 0;
    int64_t violations = 0;
    int maxOpaqueBlackChannel = 0;
    int minOpaqueWhiteChannel = 255;
    int minOpaqueAlpha = 255;
    int maxTransparentAlpha = 0;
    int maxTransparentBlackChannel = 0;
    int maxDarkDelta = 0;
    int fallbacks = 0;
    std::string firstViolation;
    bool passed = false;
};

/** @return                             Failed assertions recorded so far in the running test. */
inline int failedTestPartsForTest() {
    const ::testing::TestResult *result = ::testing::UnitTest::GetInstance()->current_test_info()->result();
    int failed = 0;
    for (int i = 0; i < result->total_part_count(); i++)
        failed += result->GetTestPartResult(i).failed() ? 1 : 0;
    return failed;
}

/**
 * Checks one read-back level of the synthetic array. Texels within `margin` of a quadrant edge are skipped, so only
 * texels whose whole filter footprint lies in one region are judged.
 */
inline void checkBitmapIntegrityLevelForTest(std::span<const Color> pixels, int size, int level, int colorTolerance,
                                             int alphaTolerance, BitmapIntegrityResultForTest *result) {
    using enum BitmapRegionKindForTest;
    const int half = size / 2;
    const int margin = level == 0 ? 0 : 2;
    auto skipped = [&](int v) { return v < margin || v >= size - margin || (v >= half - margin && v < half + margin); };
    for (int layer = 0; layer < BITMAP_INTEGRITY_LAYERS_FOR_TEST; layer++) {
        for (int y = 0; y < size; y++) {
            if (skipped(y))
                continue;
            for (int x = 0; x < size; x++) {
                if (skipped(x))
                    continue;
                const Color pixel = pixels[(static_cast<size_t>(layer) * size + y) * size + x];
                const BitmapRegionForTest region = bitmapIntegrityRegionForTest(layer, bitmapIntegrityQuadrantForTest(x, y, size));
                const int maxChannel = std::max({pixel.r, pixel.g, pixel.b});
                const int minChannel = std::min({pixel.r, pixel.g, pixel.b});
                bool ok = true;
                switch (region.kind) {
                case OpaqueBlack:
                    result->maxOpaqueBlackChannel = std::max(result->maxOpaqueBlackChannel, maxChannel);
                    result->minOpaqueAlpha = std::min<int>(result->minOpaqueAlpha, pixel.a);
                    ok = maxChannel <= colorTolerance && pixel.a >= 255 - alphaTolerance;
                    break;
                case OpaqueWhite:
                    result->minOpaqueWhiteChannel = std::min(result->minOpaqueWhiteChannel, minChannel);
                    result->minOpaqueAlpha = std::min<int>(result->minOpaqueAlpha, pixel.a);
                    ok = minChannel >= 255 - colorTolerance && pixel.a >= 255 - alphaTolerance;
                    break;
                case OpaqueDark: {
                    const int delta = std::max({std::abs(pixel.r - region.color.r), std::abs(pixel.g - region.color.g),
                                                std::abs(pixel.b - region.color.b)});
                    result->maxDarkDelta = std::max(result->maxDarkDelta, delta);
                    result->minOpaqueAlpha = std::min<int>(result->minOpaqueAlpha, pixel.a);
                    ok = delta <= colorTolerance && pixel.a >= 255 - alphaTolerance;
                    break;
                }
                case TransparentBlack:
                    result->maxTransparentAlpha = std::max<int>(result->maxTransparentAlpha, pixel.a);
                    result->maxTransparentBlackChannel = std::max(result->maxTransparentBlackChannel, maxChannel);
                    ok = pixel.a <= alphaTolerance && maxChannel <= colorTolerance;
                    break;
                case TransparentWhite:
                    result->maxTransparentAlpha = std::max<int>(result->maxTransparentAlpha, pixel.a);
                    ok = pixel.a <= alphaTolerance;
                    break;
                }
                result->checkedTexels++;
                if (!ok) {
                    if (result->violations == 0)
                        result->firstViolation = fmt::format("level {} layer {} ({},{}) source {},{},{},{} read {},{},{},{}", level, layer, x, y,
                                                             region.color.r, region.color.g, region.color.b, region.color.a,
                                                             pixel.r, pixel.g, pixel.b, pixel.a);
                    result->violations++;
                }
            }
        }
    }
}

/**
 * Builds a synthetic world array under `profile` through the production builder on a scratch texture, then reads its
 * levels back. Opaque black must stay black and opaque, transparent texels must stay transparent (never opaque white),
 * white must stay white and dark colors must keep their value, within DXT5 tolerance when compressed. Also checks the
 * storage, mip completeness and sampler state. Restores the caller's settings, texture unit, array binding, pixel
 * buffer bindings and pixel-store state, and deletes the scratch texture. Run on the game thread, desktop GL only.
 */
inline void checkWorldBitmapIntegrityProfileForTest(OpenGLRenderer &gl, const RendererProfileForTest &profile,
                                                    BitmapIntegrityResultForTest *result) {
    constexpr GLenum anisotropyToken = 0x84FE; // EXT/ARB anisotropic filtering, absent from the core-only headers.
    constexpr GLint dxt5Format = 0x83F3; // GL_COMPRESSED_RGBA_S3TC_DXT5_EXT.
    constexpr int size = BITMAP_INTEGRITY_SIZE_FOR_TEST;
    constexpr int layerCount = BITMAP_INTEGRITY_LAYERS_FOR_TEST;
    const int failuresBefore = failedTestPartsForTest();
    result->profile = std::string(profile.name);
    const std::string label = fmt::format("bitmap integrity {}", profile.name);

    ASSERT_NE(engine->config->graphics.Renderer.value(), RENDERER_OPENGL_ES) << label; // Readback needs glGetTexImage.
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": GL error pending on entry";

    GameConfig &config = *engine->config;
    const RendererProfileForTest caller = RendererProfileForTest::current(config, "caller");
    MM_AT_SCOPE_EXIT(caller.apply(config));
    profile.apply(config);

    GLint active = 0, originalArray = 0, packBuffer = 0, unpackBuffer = 0;
    std::array<std::pair<GLenum, GLint>, 12> pixelStore = {{
        {GL_PACK_ALIGNMENT, 4}, {GL_PACK_ROW_LENGTH, 0}, {GL_PACK_SKIP_ROWS, 0}, {GL_PACK_SKIP_PIXELS, 0},
        {GL_PACK_IMAGE_HEIGHT, 0}, {GL_PACK_SKIP_IMAGES, 0}, {GL_UNPACK_ALIGNMENT, 4}, {GL_UNPACK_ROW_LENGTH, 0},
        {GL_UNPACK_SKIP_ROWS, 0}, {GL_UNPACK_SKIP_PIXELS, 0}, {GL_UNPACK_IMAGE_HEIGHT, 0}, {GL_UNPACK_SKIP_IMAGES, 0}}};
    std::array<GLint, 12> originalPixelStore{};
    glad_glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &originalArray);
    glad_glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glad_glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
    for (size_t i = 0; i < pixelStore.size(); i++)
        glad_glGetIntegerv(pixelStore[i].first, &originalPixelStore[i]);
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": saving GL state";

    GLuint texture = 0;
    MM_AT_SCOPE_EXIT(
        if (texture)
            glad_glDeleteTextures(1, &texture);
        glad_glBindTexture(GL_TEXTURE_2D_ARRAY, originalArray);
        glad_glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
        glad_glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpackBuffer);
        for (size_t i = 0; i < pixelStore.size(); i++)
            glad_glPixelStorei(pixelStore[i].first, originalPixelStore[i]);
        glad_glActiveTexture(active);
        EXPECT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": restoring GL state");

    // Client-memory transfers with tightly packed rows.
    glad_glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glad_glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (const auto &[name, value] : pixelStore)
        glad_glPixelStorei(name, value);
    glad_glGenTextures(1, &texture);
    glad_glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": scratch texture setup";
    ASSERT_NE(texture, 0u) << label;

    {
        std::vector<std::vector<Color>> layers(layerCount, std::vector<Color>(static_cast<size_t>(size) * size));
        for (int layer = 0; layer < layerCount; layer++)
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                    layers[layer][static_cast<size_t>(y) * size + x] = bitmapIntegrityRegionForTest(layer, bitmapIntegrityQuadrantForTest(x, y, size)).color;
        const int fallbacksBefore = gl.worldTextureFallbacksForTest();
        OpenGLRendererTestAccess::buildWorldTextureArray(gl, size, size, false, layers);
        result->fallbacks = gl.worldTextureFallbacksForTest() - fallbacksBefore;
    } // Source layers are released before readback.
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": build";
    result->built = true;

    GLint compressed = GL_FALSE, width = 0, height = 0, depth = 0, minFilter = 0, magFilter = 0, baseLevel = -1, maxLevel = 0;
    GLfloat bias = -1, anisotropy = 0;
    glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
    glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &result->internalFormat);
    glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &width);
    glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
    glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &depth);
    glad_glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, &minFilter);
    glad_glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, &magFilter);
    glad_glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, &baseLevel);
    glad_glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, &maxLevel);
    glad_glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_LOD_BIAS, &bias);
    if (gl.supportsAnisotropyForTest())
        glad_glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, anisotropyToken, &anisotropy);
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": state query";

    result->compressed = compressed == GL_TRUE;
    result->expectedCompressed = world_texture::shouldCompress(profile.compressWorldTextures, OpenGLRendererTestAccess::supportsS3tc(gl), size, size);
    result->mipmapped = profile.worldMipmaps && result->fallbacks == 0;
    EXPECT_EQ(result->fallbacks, 0) << label;
    EXPECT_EQ(width, size) << label;
    EXPECT_EQ(height, size) << label;
    EXPECT_EQ(depth, layerCount) << label;
    EXPECT_EQ(result->compressed, result->expectedCompressed) << label; // The DXT5 path must really be exercised.
    EXPECT_EQ(result->internalFormat, result->compressed ? dxt5Format : GL_RGBA8) << label;
    EXPECT_EQ(magFilter, GL_LINEAR) << label;
    EXPECT_EQ(baseLevel, 0) << label;
    EXPECT_EQ(maxLevel, 1000) << label;
    EXPECT_EQ(minFilter, result->mipmapped ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR) << label;
    EXPECT_EQ(bias, 0.0f) << label;
    if (gl.supportsAnisotropyForTest())
        EXPECT_FLOAT_EQ(anisotropy, world_texture::effectiveAnisotropy(profile.anisotropy, result->mipmapped, true,
                                                                       gl.maxAnisotropyForTest())) << label;

    // Mip completeness: every level down to 1x1 when mipmapped, only the base level otherwise.
    int expectedLevels = 1;
    if (result->mipmapped) {
        for (int extent = size; extent > 1; extent /= 2)
            expectedLevels++;
    }
    for (int level = 0; level <= expectedLevels; level++) {
        GLint levelWidth = 0, levelHeight = 0, levelDepth = 0;
        glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, level, GL_TEXTURE_WIDTH, &levelWidth);
        glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, level, GL_TEXTURE_HEIGHT, &levelHeight);
        glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, level, GL_TEXTURE_DEPTH, &levelDepth);
        ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": level " << level << " query";
        if (level == expectedLevels) {
            EXPECT_EQ(levelWidth, 0) << label << ": unexpected level " << level;
            break;
        }
        EXPECT_EQ(levelWidth, std::max(1, size >> level)) << label << ": level " << level;
        EXPECT_EQ(levelHeight, std::max(1, size >> level)) << label << ": level " << level;
        EXPECT_EQ(levelDepth, layerCount) << label << ": level " << level;
        if (levelWidth > 0)
            result->levels++;
    }

    // Uniform 4x4 blocks of black, white, zero and full alpha are exact in DXT5. Colors allow 565 endpoint rounding.
    const int checkedLevels = result->mipmapped ? BITMAP_INTEGRITY_CHECKED_MIP_LEVELS_FOR_TEST : 1;
    for (int level = 0; level < checkedLevels; level++) {
        const int extent = size >> level;
        std::vector<Color> pixels(static_cast<size_t>(extent) * extent * layerCount);
        glad_glGetTexImage(GL_TEXTURE_2D_ARRAY, level, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << label << ": level " << level << " readback";
        const int colorTolerance = result->compressed ? 8 : (level == 0 ? 0 : 1);
        const int alphaTolerance = result->compressed ? 4 : (level == 0 ? 0 : 1);
        checkBitmapIntegrityLevelForTest(pixels, extent, level, colorTolerance, alphaTolerance, result);
        result->checkedLevels++;
    }
    EXPECT_GT(result->checkedTexels, 0) << label;
    EXPECT_EQ(result->violations, 0) << label << ": first violation " << result->firstViolation;
    result->passed = failedTestPartsForTest() == failuresBefore;
}

/** Legacy and new profiles, in that order. Run on the game thread. */
inline void checkWorldBitmapIntegrityForTest(OpenGLRenderer &gl, std::vector<BitmapIntegrityResultForTest> *results) {
    for (const RendererProfileForTest &profile : {legacyRendererProfileForTest(), newRendererProfileForTest()}) {
        results->emplace_back();
        checkWorldBitmapIntegrityProfileForTest(gl, profile, &results->back());
        const BitmapIntegrityResultForTest &result = results->back();
        fmt::print("bitmap integrity {}: {}, {} format 0x{:X}, {} levels, {} texels checked, {} violations, fallbacks {}\n",
                   result.profile, result.passed ? "pass" : "FAIL", result.compressed ? "compressed" : "uncompressed",
                   result.internalFormat, result.levels, result.checkedTexels, result.violations, result.fallbacks);
        if (::testing::Test::HasFatalFailure())
            return;
    }
}

/** Writes one CSV row per profile. Synthetic layers only, it complements the original-palette bitmap audit. */
inline void writeWorldBitmapIntegrityForTest(const std::string &path, std::string_view scene, int mapId, std::string_view mapFile,
                                             const std::vector<BitmapIntegrityResultForTest> &results) {
    std::ofstream output(path);
    ASSERT_TRUE(output.good()) << path;
    output << "scene,map_id,map_file,profile,width,height,layers,built,expected_compressed,compressed,internal_format,"
              "mipmapped,levels,checked_levels,checked_texels,violations,max_opaque_black_channel,min_opaque_white_channel,"
              "min_opaque_alpha,max_transparent_alpha,max_transparent_black_channel,max_dark_delta,fallbacks,result\n";
    for (const BitmapIntegrityResultForTest &r : results)
        output << fmt::format("{},{},{},{},{},{},{},{},{},{},0x{:X},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", scene, mapId, mapFile,
                              r.profile, BITMAP_INTEGRITY_SIZE_FOR_TEST, BITMAP_INTEGRITY_SIZE_FOR_TEST, BITMAP_INTEGRITY_LAYERS_FOR_TEST,
                              r.built ? 1 : 0, r.expectedCompressed ? 1 : 0, r.compressed ? 1 : 0, r.internalFormat,
                              r.mipmapped ? 1 : 0, r.levels, r.checkedLevels, r.checkedTexels, r.violations, r.maxOpaqueBlackChannel,
                              r.minOpaqueWhiteChannel, r.minOpaqueAlpha, r.maxTransparentAlpha, r.maxTransparentBlackChannel,
                              r.maxDarkDelta, r.fallbacks, r.passed ? "pass" : "fail");
    output.close();
    ASSERT_TRUE(output.good()) << path;
}
