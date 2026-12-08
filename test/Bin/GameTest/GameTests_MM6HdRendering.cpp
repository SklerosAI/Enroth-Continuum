#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

#include <glad/gl.h> // NOLINT: not a C system header.

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Resources/ResourceManager.h"

class TestSpriteIndexLoader : public ImageLoader {
 public:
    TestSpriteIndexLoader() : ImageLoader(nullptr, "synthetic-indexed") {}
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

GAME_TEST(MM6HdRendering, NativeIndicesMatchLegacyPixels) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    GrayscaleImage indices = engine->resources()->spriteIndices("tree01");
    RgbaImage legacy = engine->resources()->sprite("tree01");
    ASSERT_TRUE(indices);
    ASSERT_EQ(indices.size(), legacy.size());
    for (size_t i = 0; i < indices.pixels().size(); i++) {
        uint8_t index = indices.pixels()[i];
        EXPECT_EQ(legacy.pixels()[i], Color(index, 0, 0, index ? 255 : 0));
    }
    EXPECT_FALSE(engine->resources()->spriteIndices("not-a-sprite"));
}

GAME_TEST(MM6HdRendering, CompactPickingAndTextureRecreationKeepOneByteCpuCopy) {
    auto loader = std::make_unique<TestSpriteIndexLoader>();
    auto *counter = loader.get();
    auto image = GraphicsImage::CreateIndexed(std::move(loader));
    EXPECT_EQ(image->size(), Sizei(3, 2));
    EXPECT_EQ(counter->loads, 0); // Size-only admission does not decode pixels.
    EXPECT_FALSE(image->isPixelNonzero(Pointi(0, 0)));
    EXPECT_TRUE(image->isPixelNonzero(Pointi(1, 0)));
    EXPECT_TRUE(image->isPixelNonzero(Pointi(2, 0)));
    EXPECT_EQ(image->retainedPixelBytes(), 6u);
    EXPECT_TRUE(image->renderId());
    image->releaseRenderId();
    EXPECT_TRUE(image->renderId());
    EXPECT_EQ(counter->loads, 1);
    EXPECT_EQ(image->retainedPixelBytes(), 6u);
}

GAME_TEST(MM6HdRendering, ExplicitRgbaCompatibilityViewPreservesIndexAndMask) {
    auto image = GraphicsImage::CreateIndexed(std::make_unique<TestSpriteIndexLoader>());
    RgbaImage &expanded = image->rgba();
    ASSERT_EQ(expanded.size(), Sizei(3, 2));
    EXPECT_EQ(expanded[0][0], Color());
    EXPECT_EQ(expanded[0][1], Color(1, 0, 0, 255));
    EXPECT_EQ(expanded[0][2], Color(255, 0, 0, 255));
    expanded[0][0] = Color(10, 0, 0, 255);
    EXPECT_TRUE(image->isPixelNonzero(Pointi(0, 0)));
    EXPECT_EQ(image->retainedPixelBytes(), 30u);
}

GAME_TEST(MM6HdRendering, AssetSettingSelectsCompactStorage) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    engine->config->graphics.MM6CompactSprites.setValue(true);
    pSpriteFrameTable->resetLoadedSprites();
    assets->releaseSprites();
    auto *image = assets->getSprite("tree01");
    ASSERT_NE(image, nullptr);
    const Sizei size = image->size();
    image->isPixelNonzero(Pointi(0, 0));
    EXPECT_EQ(image->retainedPixelBytes(), static_cast<size_t>(size.w) * size.h);
    EXPECT_TRUE(image->renderId());
    EXPECT_EQ(image->retainedPixelBytes(), static_cast<size_t>(size.w) * size.h);
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuOddWidthStorageAndReload) {
    ASSERT_NE(dynamic_cast<OpenGLRenderer *>(render), nullptr);
    ASSERT_FALSE(window->isVisible());
    game.runGameRoutine([&] {
        auto image = GraphicsImage::CreateIndexed(std::make_unique<TestSpriteIndexLoader>());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
        GLuint id = image->renderId().value();
        GLint alignment = 0;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
        EXPECT_EQ(alignment, 8);
        glBindTexture(GL_TEXTURE_2D, id);
        GLint format = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        EXPECT_EQ(format, GL_RG8);
        GLint swizzle[4] = {};
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzle);
        EXPECT_EQ(swizzle[0], GL_RED);
        EXPECT_EQ(swizzle[1], GL_ZERO);
        EXPECT_EQ(swizzle[2], GL_ZERO);
        EXPECT_EQ(swizzle[3], GL_GREEN);
        // Readback checks native index zero, low indices and 255 without any CPU RGBA expansion.
        Color pixels[6];
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        EXPECT_EQ(pixels[0], Color(0, 0, 0, 255));
        EXPECT_EQ(pixels[1], Color(1, 255, 0, 255));
        EXPECT_EQ(pixels[2], Color(255, 255, 0, 255));
        EXPECT_EQ(pixels[4], Color(0, 0, 0, 255));
        glBindTexture(GL_TEXTURE_2D, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        image->releaseRenderId();
        EXPECT_TRUE(image->renderId());
        EXPECT_EQ(image->retainedPixelBytes(), 6u);
        ASSERT_FALSE(window->isVisible());
    });
}
