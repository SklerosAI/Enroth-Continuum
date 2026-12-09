#include <cstdint>
#include <memory>
#include <utility>

#include <glad/gl.h> // NOLINT: not a C system header.

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Resources/ResourceManager.h"

#include "WorldTextureStateForTest.h"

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
    auto loader = std::make_unique<OddWidthIndexedSpriteLoaderForTest>();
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
    auto image = GraphicsImage::CreateIndexed(std::make_unique<OddWidthIndexedSpriteLoaderForTest>());
    RgbaImage &expanded = image->rgba();
    ASSERT_EQ(expanded.size(), Sizei(3, 2));
    EXPECT_EQ(expanded[0][0], Color());
    EXPECT_EQ(expanded[0][1], Color(1, 0, 0, 255));
    EXPECT_EQ(expanded[0][2], Color(255, 0, 0, 255));
    expanded[0][0] = Color(10, 0, 0, 255);
    EXPECT_TRUE(image->isPixelNonzero(Pointi(0, 0)));
    EXPECT_EQ(image->retainedPixelBytes(), 30u);
}

GAME_TEST(MM6HdRendering, CompactSpriteStorageIsDefaultAndOptOut) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    checkCompactSpriteStorageForTest();
}

GAME_TEST(MM6HdRendering, SharedRendererSettingsDefaultsAndValidation) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    checkRendererSettingsDefaultsForTest();
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuOddWidthStorageAndReload) {
    ASSERT_NE(dynamic_cast<OpenGLRenderer *>(render), nullptr);
    ASSERT_FALSE(window->isVisible());
    game.runGameRoutine([&] {
        checkIndexedSpriteGpuStorageForTest();
        ASSERT_FALSE(window->isVisible());
    });
}
