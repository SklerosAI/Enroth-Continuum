#pragma once

#include <glad/gl.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <span>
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
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Renderer/WorldTextureSettings.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/TextureFrameTable.h"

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

inline void applyDefaultRendererSettings(GameConfig &config) {
    auto &graphics = config.graphics;
    graphics.CompactSprites.setValue(graphics.CompactSprites.defaultValue());
    graphics.CompressWorldTextures.setValue(graphics.CompressWorldTextures.defaultValue());
    graphics.WorldMipmaps.setValue(graphics.WorldMipmaps.defaultValue());
    graphics.WorldTextureAnisotropy.setValue(graphics.WorldTextureAnisotropy.defaultValue());
    graphics.WorldTextureScale.setValue(graphics.WorldTextureScale.defaultValue());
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
 * @param gl                            Renderer whose world arrays are checked.
 * @param expected                      Required sampler and storage settings.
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
 * @param face                          Outdoor model face with a texture.
 * @return                              Every bitmap the face can show: its texture, or each distinct animation frame.
 */
inline std::vector<GraphicsImage *> outdoorFaceBitmapsForTest(const BLVFace &face) {
    if (!face.IsAnimated())
        return {face.GetTexture()};
    std::vector<GraphicsImage *> result;
    const Duration length = pTextureFrameTable->animationLength(face.animationId);
    Duration time;
    do {
        GraphicsImage *frame = pTextureFrameTable->animationFrame(face.animationId, time);
        if (frame && std::ranges::find(result, frame) == result.end())
            result.push_back(frame);
        time += 1_ticks;
    } while (time < length);
    return result;
}

/**
 * @param name                          Name of an image in `bitmaps.lod`.
 * @return                              Its RGBA decoding, the way `Bitmaps_LOD_Loader` loads it.
 */
inline RgbaImage nativeBitmapForTest(std::string_view name) {
    RgbaImage result = engine->resources()->bitmap(name);
    if (!result)
        result = engine->resources()->bitmap("pending"); // A missing bitmap loads as the placeholder.
    return result;
}

/**
 * @param layer                         One read-back layer of a world array.
 * @param bitmap                        Bitmap the layer must hold.
 * @param compressed                    Whether the array is stored as DXT5.
 * @return                              Whether `layer` holds `bitmap`. RGBA8 storage must match exactly. DXT5 blocks
 *                                      move texels, so compressed storage must stay within a mean channel error of 16.
 */
inline bool worldLayerHoldsBitmapForTest(std::span<const Color> layer, const RgbaImage &bitmap, bool compressed) {
    const std::span<const Color> expected = bitmap.pixels();
    if (layer.size() != expected.size())
        return false;
    if (!compressed)
        return std::ranges::equal(layer, expected);
    int64_t error = 0;
    for (size_t i = 0; i < layer.size(); i++)
        error += std::abs(layer[i].r - expected[i].r) + std::abs(layer[i].g - expected[i].g) +
                 std::abs(layer[i].b - expected[i].b) + std::abs(layer[i].a - expected[i].a);
    return error <= static_cast<int64_t>(layer.size()) * 4 * 16;
}

/** Textured faces of the loaded outdoor map's models without the invisible flag, and those that hold an array layer. */
struct OutdoorModelFaceLayersForTest {
    int eligible = 0;
    int checked = 0;
};

/**
 * Checks that every outdoor model face with an assigned layer samples one of its own bitmaps. Reads each outdoor model
 * array back once and compares the face's layer with the native decoding of its texture, or of any frame of its
 * animation. `wtrtyl` must sit at array 0, layer 0, the animated water. Restores the texture unit, array binding,
 * pixel pack buffer and pack state. Run on the game thread of a desktop GL renderer after a world draw.
 *
 * @param gl                            Renderer whose outdoor model arrays are read back.
 * @param label                         Context for failure messages.
 * @return                              Textured faces without the invisible flag, and those of them that hold a layer.
 *                                      A face retextured after the last array build holds none until it is drawn.
 */
inline OutdoorModelFaceLayersForTest checkOutdoorModelFaceLayersForTest(OpenGLRenderer &gl, std::string_view label) {
    OutdoorModelFaceLayersForTest result;
    if (engine->config->graphics.Renderer.value() == RENDERER_OPENGL_ES) {
        ADD_FAILURE() << label << ": array readback needs desktop GL";
        return result;
    }

    const std::vector<GLuint> arrays = gl.outdoorModelTextureArraysForTest();
    std::map<int, std::vector<const BLVFace *>> facesByUnit;
    for (const BSPModel &model : pOutdoor->pBModels) {
        for (int faceId : model.faces) {
            const BLVFace &face = pOutdoor->faces[faceId];
            if (face.Invisible() || !face.GetTexture())
                continue;
            result.eligible++;
            if (face.texlayer == -1)
                continue;
            if (face.texunit < 0 || face.texunit >= static_cast<int>(arrays.size()) || !arrays[face.texunit]) {
                ADD_FAILURE() << label << ": face " << faceId << " has no array at unit " << face.texunit;
                continue;
            }
            facesByUnit[face.texunit].push_back(&face);
        }
    }

    constexpr std::array<std::pair<GLenum, GLint>, 6> pack = {{
        {GL_PACK_ALIGNMENT, 4}, {GL_PACK_ROW_LENGTH, 0}, {GL_PACK_SKIP_ROWS, 0}, {GL_PACK_SKIP_PIXELS, 0},
        {GL_PACK_IMAGE_HEIGHT, 0}, {GL_PACK_SKIP_IMAGES, 0}}};
    std::array<GLint, pack.size()> originalPack{};
    GLint active = 0, original = 0, packBuffer = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &original);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    for (size_t i = 0; i < pack.size(); i++)
        glGetIntegerv(pack[i].first, &originalPack[i]);
    MM_AT_SCOPE_EXIT(
        for (size_t i = 0; i < pack.size(); i++)
            glPixelStorei(pack[i].first, originalPack[i]);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);
        glBindTexture(GL_TEXTURE_2D_ARRAY, original);
        glActiveTexture(active));
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    for (const auto &[name, value] : pack)
        glPixelStorei(name, value);

    for (const auto &[unit, faces] : facesByUnit) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, arrays[unit]);
        GLint width = 0, height = 0, layers = 0, compressed = GL_FALSE;
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
        const std::string where = fmt::format("{}: outdoor model array {} {}x{}x{}", label, unit, width, height, layers);
        if (width <= 0 || height <= 0 || layers <= 0) {
            ADD_FAILURE() << where << " is empty";
            continue;
        }
        const size_t layerTexels = static_cast<size_t>(width) * height;
        std::vector<Color> pixels(layerTexels * layers);
        glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        EXPECT_EQ(glad_glGetError(), GL_NO_ERROR) << where << " readback";

        std::map<std::pair<std::string, int>, bool> holds;
        for (const BLVFace *face : faces) {
            std::string names;
            bool matched = false;
            for (GraphicsImage *frame : outdoorFaceBitmapsForTest(*face)) {
                const std::string &name = frame->name();
                names += fmt::format(" {}", name);
                if (ascii::noCaseEquals(name, "wtrtyl")) {
                    matched = face->texunit == 0 && face->texlayer == 0;
                } else if (frame->width() == width && frame->height() == height && face->texlayer < layers) {
                    auto [known, inserted] = holds.try_emplace({name, face->texlayer}, false);
                    if (inserted) {
                        const std::span<const Color> layer(pixels.data() + layerTexels * face->texlayer, layerTexels);
                        known->second = worldLayerHoldsBitmapForTest(layer, nativeBitmapForTest(name), compressed);
                    }
                    matched = known->second;
                }
                if (matched)
                    break;
            }
            EXPECT_TRUE(matched) << where << ": face " << face->faceId << " layer " << face->texlayer
                                 << " samples none of its bitmaps," << names;
            result.checked++;
        }
    }
    fmt::print("{}: {} outdoor model faces in {} arrays checked, {} drawable\n", label, result.checked, facesByUnit.size(),
               result.eligible);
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
 * @param game                          Controller that draws frames and switches renderer profiles.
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
            if (outdoor) {
                EXPECT_EQ(gl->terrainPremultipliedLandForTest(), expected.mipmaps) << label;
                const OutdoorModelFaceLayersForTest faces = checkOutdoorModelFaceLayersForTest(*gl, label);
                if (rebuild)
                    EXPECT_EQ(faces.checked, faces.eligible) << label; // A rebuild assigns every textured face a layer.
            }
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
