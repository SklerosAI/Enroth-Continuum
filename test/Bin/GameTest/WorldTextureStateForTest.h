#pragma once

#include <glad/gl.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Renderer/WorldTextureSettings.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

#include "OffscreenCaptureForTest.h"
#include "RendererBenchmarkForTest.h"
#include "RendererBitmapIntegrityForTest.h"

/**
 * The documented legacy renderer opt-out, see `docs/renderer-settings.md`. Matches the pre-change renderer: RGBA
 * sprites, uncompressed linear world arrays without a mip chain, no anisotropy and original-size bitmaps.
 */
inline void applyLegacyRendererSettings(GameConfig &config) {
    config.graphics.CompactSprites.setValue(false);
    config.graphics.CompressWorldTextures.setValue(false);
    config.graphics.WorldMipmaps.setValue(false);
    config.graphics.WorldTextureAnisotropy.setValue(1);
    config.graphics.WorldTextureScale.setValue(1);
}

/**
 * Shipped defaults and validation on a fresh config. Graphics settings survive the trace reset between tests.
 */
inline void checkRendererSettingsDefaultsForTest() {
    GameConfig defaults;
    auto &graphics = defaults.graphics;
    EXPECT_TRUE(graphics.CompactSprites.value());
    EXPECT_TRUE(graphics.CompressWorldTextures.value());
    EXPECT_TRUE(graphics.WorldMipmaps.value());
    EXPECT_EQ(graphics.WorldTextureAnisotropy.value(), 16);
    EXPECT_EQ(graphics.WorldTextureScale.value(), 1);

    graphics.WorldTextureAnisotropy.setValue(0);
    EXPECT_EQ(graphics.WorldTextureAnisotropy.value(), 1);
    graphics.WorldTextureAnisotropy.setValue(64);
    EXPECT_EQ(graphics.WorldTextureAnisotropy.value(), 16);
    graphics.WorldTextureAnisotropy.setValue(4);
    EXPECT_EQ(graphics.WorldTextureAnisotropy.value(), 4);

    for (int scale : {1, 2, 4, 8}) {
        graphics.WorldTextureScale.setValue(scale);
        EXPECT_EQ(graphics.WorldTextureScale.value(), scale);
    }
    for (int scale : {0, 3, 16, -4}) {
        graphics.WorldTextureScale.setValue(scale);
        EXPECT_EQ(graphics.WorldTextureScale.value(), 1) << scale;
    }

    applyLegacyRendererSettings(defaults);
    EXPECT_FALSE(graphics.CompactSprites.value());
    EXPECT_FALSE(graphics.CompressWorldTextures.value());
    EXPECT_FALSE(graphics.WorldMipmaps.value());
    EXPECT_EQ(graphics.WorldTextureAnisotropy.value(), 1);
    EXPECT_EQ(graphics.WorldTextureScale.value(), 1);
}

/**
 * Drops cached sprites so the next lookup follows the current `compact_sprites`. Storage-mode tests release these
 * on entry and exit, and restore the caller's setting.
 */
inline void releaseCachedSpritesForTest() {
    pSpriteFrameTable->resetLoadedSprites();
    assets->releaseSprites();
}

/** @return                              First single-image sprite of the frame table present in sprites.lod. */
inline std::string firstShippedSpriteNameForTest() {
    for (const SpriteFrame &frame : pSpriteFrameTable->pSpriteSFrames)
        // Native placeholder entries can exist in the archive without containing a drawable sprite.
        if ((frame.flags & SPRITE_FRAME_IMAGE1) && !frame.textureName.empty() &&
            !ascii::noCaseEquals(frame.textureName, "pending") && !ascii::noCaseEquals(frame.textureName, "null") &&
            engine->resources()->hasSprite(frame.textureName))
            return frame.textureName;
    return {};
}

/**
 * Title-neutral CPU check of compact sprite storage: the default keeps one byte per pixel through texture creation
 * and reload, matches the RGBA decoding pixel for pixel, and the opt-out restores RGBA storage.
 */
inline void checkCompactSpriteStorageForTest() {
    const bool previous = engine->config->graphics.CompactSprites.value();
    MM_AT_SCOPE_EXIT(engine->config->graphics.CompactSprites.setValue(previous));
    ASSERT_TRUE(engine->config->graphics.CompactSprites.defaultValue());
    engine->config->graphics.CompactSprites.setValue(true);
    const std::string name = firstShippedSpriteNameForTest();
    ASSERT_FALSE(name.empty());
    const GrayscaleImage indices = engine->resources()->spriteIndices(name);
    const RgbaImage legacy = engine->resources()->sprite(name);
    ASSERT_TRUE(indices);
    ASSERT_EQ(indices.size(), legacy.size());
    const size_t area = indices.pixels().size();

    releaseCachedSpritesForTest();
    MM_AT_SCOPE_EXIT(releaseCachedSpritesForTest());

    GraphicsImage *compact = assets->getSprite(name);
    ASSERT_NE(compact, nullptr);
    for (int y = 0; y < indices.height(); y++) {
        for (int x = 0; x < indices.width(); x++) {
            const uint8_t index = indices[y][x];
            ASSERT_EQ(legacy[y][x], Color(index, 0, 0, index ? 255 : 0)) << name << " " << x << "," << y;
            ASSERT_EQ(compact->isPixelNonzero(Pointi(x, y)), index != 0) << name << " " << x << "," << y;
        }
    }
    EXPECT_EQ(compact->retainedPixelBytes(), area);
    EXPECT_TRUE(compact->renderId());
    compact->releaseRenderId();
    EXPECT_TRUE(compact->renderId()); // Recreated from the retained indices.
    EXPECT_EQ(compact->retainedPixelBytes(), area);

    releaseCachedSpritesForTest();
    engine->config->graphics.CompactSprites.setValue(false);
    GraphicsImage *rgba = assets->getSprite(name);
    ASSERT_NE(rgba, nullptr);
    const RgbaImage &expanded = rgba->rgba();
    ASSERT_EQ(expanded.size(), legacy.size());
    EXPECT_TRUE(std::ranges::equal(expanded.pixels(), legacy.pixels()));
    EXPECT_EQ(rgba->retainedPixelBytes(), area * sizeof(Color));
}

/** Odd-width 3x2 indices covering transparent zero, low indices and 255. */
class OddWidthIndexedSpriteLoaderForTest : public ImageLoader {
 public:
    OddWidthIndexedSpriteLoaderForTest() : ImageLoader(nullptr, "synthetic-indexed") {}
    RgbaImage loadRgba() override { return {}; }
    Sizei loadSize() override { return Sizei(3, 2); }
    GrayscaleImage loadIndices() override {
        loads++;
        auto image = GrayscaleImage::uninitialized(3, 2);
        const uint8_t pixels[] = {0, 1, 255, 2, 0, 127};
        std::copy(std::begin(pixels), std::end(pixels), image.pixels().begin());
        return image;
    }
    int loads = 0;
};

/**
 * Real-GL check of indexed sprite storage. Run on the game thread of a hidden OpenGL window.
 * RG8 storage, the four per-component swizzles GLES also accepts, the caller's unpack alignment, readback of the raw
 * channels and recreation from the retained one-byte copy.
 */
inline void checkIndexedSpriteGpuStorageForTest() {
    ASSERT_NE(engine->config->graphics.Renderer.value(), RENDERER_OPENGL_ES); // Hidden captures select desktop GL.
    auto image = GraphicsImage::CreateIndexed(std::make_unique<OddWidthIndexedSpriteLoaderForTest>());
    GLint originalAlignment = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &originalAlignment);
    MM_AT_SCOPE_EXIT(glPixelStorei(GL_UNPACK_ALIGNMENT, originalAlignment); glBindTexture(GL_TEXTURE_2D, 0));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);

    const GLuint id = image->renderId().value();
    GLint alignment = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    EXPECT_EQ(alignment, 8);
    glBindTexture(GL_TEXTURE_2D, id);
    GLint format = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
    EXPECT_EQ(format, GL_RG8);
    const std::pair<GLenum, GLint> swizzles[] = {
        {GL_TEXTURE_SWIZZLE_R, GL_RED}, {GL_TEXTURE_SWIZZLE_G, GL_ZERO},
        {GL_TEXTURE_SWIZZLE_B, GL_ZERO}, {GL_TEXTURE_SWIZZLE_A, GL_GREEN}};
    for (const auto &[component, expected] : swizzles) {
        GLint value = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, component, &value);
        EXPECT_EQ(value, expected) << component;
    }
    // Readback is of the stored channels, before the swizzle: index, mask, 0, 1.
    Color pixels[6];
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    EXPECT_EQ(pixels[0], Color(0, 0, 0, 255));
    EXPECT_EQ(pixels[1], Color(1, 255, 0, 255));
    EXPECT_EQ(pixels[2], Color(255, 255, 0, 255));
    EXPECT_EQ(pixels[3], Color(2, 255, 0, 255));
    EXPECT_EQ(pixels[4], Color(0, 0, 0, 255));
    EXPECT_EQ(pixels[5], Color(127, 255, 0, 255));
    glBindTexture(GL_TEXTURE_2D, 0);
    image->releaseRenderId();
    EXPECT_TRUE(image->renderId());
    EXPECT_EQ(image->retainedPixelBytes(), 6u);
    EXPECT_EQ(glad_glGetError(), GL_NO_ERROR);
}

/** What the world arrays must look like for one renderer profile. */
struct WorldTextureExpectationForTest {
    bool mipmaps = true;
    int anisotropy = world_texture::MAX_ANISOTROPY;
    bool compression = true;
};

struct WorldTextureStateResultForTest {
    int arrays = 0;
    int fallbacks = 0;
};

/**
 * Checks the sampler and storage state of every world array the renderer holds. Run on the game thread after a world
 * draw. An array that fell back from mipmaps must show exactly the documented fallback: linear filtering, a maximum
 * level of zero and no anisotropy.
 *
 * @param label                         Profile name for failure messages.
 */
inline WorldTextureStateResultForTest checkWorldTextureStateForTest(OpenGLRenderer &gl, const WorldTextureExpectationForTest &expected,
                                                                    std::string_view label) {
    constexpr GLenum anisotropyToken = 0x84FE; // EXT/ARB anisotropic filtering, absent from the core-only headers.
    const bool desktop = engine->config->graphics.Renderer.value() != RENDERER_OPENGL_ES;
    GLint active = 0, original = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &original);
    MM_AT_SCOPE_EXIT(glBindTexture(GL_TEXTURE_2D_ARRAY, original); glActiveTexture(active));

    WorldTextureStateResultForTest result;
    for (GLuint texture : gl.worldTextureArraysForTest()) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        GLint width = 0, height = 0, layers = 0, level1Width = 0, compressed = GL_FALSE, format = 0;
        GLint minFilter = 0, magFilter = 0, maxLevel = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 1, GL_TEXTURE_WIDTH, &level1Width);
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, &minFilter);
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, &magFilter);
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, &maxLevel);
        const std::string where = fmt::format("{}: array {} {}x{}x{}", label, texture, width, height, layers);
        EXPECT_GT(width, 0) << where;
        EXPECT_GT(layers, 0) << where;
        EXPECT_EQ(magFilter, GL_LINEAR) << where;

        const bool fellBack = expected.mipmaps && maxLevel == 0;
        result.fallbacks += fellBack;
        const bool mipmapped = expected.mipmaps && !fellBack;
        if (mipmapped) {
            EXPECT_EQ(minFilter, GL_LINEAR_MIPMAP_LINEAR) << where;
            EXPECT_EQ(maxLevel, 1000) << where; // Default, the whole generated chain.
            if (width > 1)
                EXPECT_EQ(level1Width, width / 2) << where;
        } else {
            EXPECT_EQ(minFilter, GL_LINEAR) << where;
            if (!expected.mipmaps) {
                EXPECT_EQ(level1Width, 0) << where; // No chain is generated when mipmaps are off.
                EXPECT_EQ(maxLevel, 1000) << where;
            }
        }

        if (compressed) {
            EXPECT_TRUE(expected.compression) << where;
            EXPECT_GE(std::min(width, height), world_texture::MIN_COMPRESSED_EXTENT) << where;
        } else {
            EXPECT_EQ(format, GL_RGBA8) << where;
        }

        if (desktop) {
            GLfloat bias = -1;
            glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_LOD_BIAS, &bias);
            EXPECT_EQ(bias, 0.0f) << where;
        }
        if (gl.supportsAnisotropyForTest()) {
            GLfloat anisotropy = 0;
            glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, anisotropyToken, &anisotropy);
            EXPECT_FLOAT_EQ(anisotropy, world_texture::effectiveAnisotropy(expected.anisotropy, mipmapped, true,
                                                                           gl.maxAnisotropyForTest())) << where;
        }
        result.arrays++;
    }
    fmt::print("{}: {} world texture arrays, {} mipmap fallbacks, anisotropy {} (device max {})\n", label, result.arrays,
               result.fallbacks, gl.supportsAnisotropyForTest() ? "available" : "unavailable", gl.maxAnisotropyForTest());
    EXPECT_EQ(glad_glGetError(), GL_NO_ERROR) << label;
    return result;
}

/**
 * Exact world texture state of the loaded map: as loaded with the default profile, after a rebuild, with a lower
 * anisotropy request and with the legacy opt-out. Each rebuild releases the arrays and draws a real frame. Restores the
 * default profile and rebuilds it before returning. Then checks synthetic bitmap integrity through the world array
 * builder under the legacy and new profiles, and with `ENROTH_RENDERER_BENCHMARK=1` times both profiles, see
 * RendererBitmapIntegrityForTest.h and RendererBenchmarkForTest.h. With `ENROTH_RENDERER_STATE_CAPTURE` their results
 * are written next to the captures.
 *
 * @param outdoor                       Whether the map has terrain, whose land layers follow the mipmap setting.
 */
inline void checkWorldTextureProfilesForTest(EngineController &game, bool outdoor) {
    auto *gl = dynamic_cast<OpenGLRenderer *>(render);
    ASSERT_NE(gl, nullptr);
    const char *capture = std::getenv("ENROTH_RENDERER_STATE_CAPTURE");
    if (capture)
        ASSERT_TRUE(isOffscreenCapturePath(capture));

    int expectedArrays = -1;
    auto check = [&](const WorldTextureExpectationForTest &expected, std::string_view label, bool rebuild) {
        int fallbacksBefore = 0;
        game.runGameRoutine([&] { fallbacksBefore = gl->worldTextureFallbacksForTest(); });
        if (rebuild)
            game.runGameRoutine([] { render->ReleaseTerrain(); render->ReleaseBSP(); });
        const RgbaImage frame = drawOffscreenGameFrame(game);
        if (capture) {
            std::string suffix(label);
            std::replace(suffix.begin(), suffix.end(), ' ', '-');
            const std::string path = fmt::format("{}-{}-{}.png", std::string_view(capture).substr(0, std::string_view(capture).size() - 4),
                                                outdoor ? "outdoor" : "indoor", suffix);
            ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
            writeOffscreenCapture(path.c_str(), frame);
        }
        game.runGameRoutine([&] {
            const WorldTextureStateResultForTest result = checkWorldTextureStateForTest(*gl, expected, label);
            EXPECT_GT(result.arrays, 0) << label;
            if (rebuild) {
                // Arrays of a previously loaded map may survive until the first rebuild, so count from there.
                if (expectedArrays < 0)
                    expectedArrays = result.arrays;
                EXPECT_EQ(result.arrays, expectedArrays) << label; // Every rebuild recreates the same arrays.
                EXPECT_EQ(result.fallbacks, gl->worldTextureFallbacksForTest() - fallbacksBefore) << label;
            }
            if (outdoor)
                EXPECT_EQ(gl->terrainPremultipliedLandForTest(), expected.mipmaps) << label;
        });
    };

    check({}, "default as loaded", false);
    check({}, "default rebuilt", true);

    engine->config->graphics.WorldTextureAnisotropy.setValue(2);
    check({.anisotropy = 2}, "anisotropy 2", true);

    applyLegacyRendererSettings(*engine->config);
    check({.mipmaps = false, .anisotropy = 1, .compression = false}, "legacy opt-out", true);

    engine->config->graphics.CompactSprites.setValue(true);
    engine->config->graphics.CompressWorldTextures.setValue(true);
    engine->config->graphics.WorldMipmaps.setValue(true);
    engine->config->graphics.WorldTextureAnisotropy.setValue(world_texture::MAX_ANISOTROPY);
    game.runGameRoutine([] { releaseCachedSpritesForTest(); }); // Drop RGBA sprites the legacy draws cached.
    check({}, "default restored", true);
    if (::testing::Test::HasFatalFailure())
        return;

    // The test profiles must match the documented opt-out and the shipped defaults.
    {
        GameConfig legacy;
        applyLegacyRendererSettings(legacy);
        EXPECT_TRUE(RendererProfileForTest::current(legacy, "legacy").sameSettings(legacyRendererProfileForTest()));
        EXPECT_TRUE(RendererProfileForTest::current(*engine->config, "current").sameSettings(newRendererProfileForTest()));
    }

    // Synthetic opaque black, white, dark and transparent layers through the production world array builder, under
    // both profiles. Complements, and does not replace, an audit of the original bitmaps.
    std::vector<BitmapIntegrityResultForTest> integrity;
    int mapId = 0;
    std::string mapFile;
    game.runGameRoutine([&] {
        mapId = static_cast<int>(std::to_underlying(engine->_currentLoadedMapId));
        mapFile = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        checkWorldBitmapIntegrityForTest(*gl, &integrity);
    });
    if (capture) {
        const std::string stem = rendererCaptureStemForTest(capture, outdoor, "bitmap-integrity");
        ASSERT_FALSE(stem.empty());
        writeWorldBitmapIntegrityForTest(stem + ".csv", outdoor ? "outdoor" : "indoor", mapId, mapFile, integrity);
    }
    if (::testing::Test::HasFatalFailure())
        return;

    // Optional GPU timing of both profiles, ENROTH_RENDERER_BENCHMARK=1. The benchmark restores the default profile
    // and releases its storage, so rebuild and recheck it through a real draw.
    bool benchmarked = false;
    runRendererBenchmarkIfRequestedForTest(game, *gl, outdoor, capture, &benchmarked);
    if (::testing::Test::HasFatalFailure())
        return;
    if (benchmarked)
        check({}, "default after benchmark", true);
}
