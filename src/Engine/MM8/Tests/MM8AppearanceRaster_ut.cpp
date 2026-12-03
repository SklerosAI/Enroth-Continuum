#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8AppearanceRaster.h"

#include "Utility/Exception.h"

namespace {

struct Fixture {
    RgbaImage portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    RgbaImage bust = RgbaImage::solid(Color(70, 80, 90), 63, 73);
    RgbaImage room = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    RgbaImage pixels = RgbaImage::solid(Color(255, 0, 0), 2, 2);
    const mm8::AppearanceSelection selection{{"test:raster-face", 2}, {"test:raster-model", 3}};
    const mm8::AppearanceEquippedItem item{ITEM_SLOT_MAIN_HAND, 7, 29, ITEM_TYPE_SINGLE_HANDED};

    Fixture() {
        pixels[0][1] = Color(0, 255, 0);
        pixels[1][0] = Color(0, 0, 255);
        pixels[1][1] = Color(12, 34, 56, 1);
    }

    mm8::AppearanceScene scene(Sizei canvas = {173, 378}, Pointi position = {4, 5}) const {
        const mm8::AppearanceImageLayer layer{{"art:body", std::nullopt}, position};
        const mm8::AppearanceModelDefinition model{selection.model, canvas, {{"body", {layer}}}, {}};
        const mm8::AppearanceModelRequirements contract{selection.model, {"body"}, {}};
        mm8::AppearanceDefinition definition;
        definition.identity = {4, selection.appearance};
        definition.name = "Synthetic raster provider";
        definition.model = selection.model;
        definition.portraits.fill({"art:portrait", std::nullopt});
        definition.innBust = {"art:bust", std::nullopt};
        definition.creationBackground = {"art:room", std::nullopt};
        const std::array<mm8::AppearanceAssetInput, 4> assets = {{{"art:portrait", portrait}, {"art:bust", bust},
            {"art:room", room}, {"art:body", pixels}}};
        mm8::AppearanceCatalog catalog(GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assets);
        return {catalog, selection, canvas, {{layer, std::nullopt, "body", {}}, {layer, item, "right-holding", "main-hand"}}};
    }
};

std::vector<RgbaImageView> views(const mm8::AppearanceRaster &raster) {
    std::vector<RgbaImageView> result;
    for (const auto &image : raster.images)
        result.push_back(image);
    return result;
}

int itemAt(const mm8::AppearanceRaster &raster, Pointi point) {
    return mm8::appearanceRasterItemAt(raster.layers, views(raster), point);
}

} // namespace

UNIT_TEST(MM8AppearanceRaster, NativeCanvasPreservesExactPixelsAndSharesRepeatedTiles) {
    Fixture source;
    const auto raster = mm8::rasterizeAppearanceScene(source.scene(), {});
    ASSERT_EQ(raster.images.size(), 1);
    ASSERT_EQ(raster.layers.size(), 2);
    EXPECT_EQ(raster.layers[0].position, Pointi(4, 5));
    EXPECT_EQ(raster.layers[1].imageIndex, raster.layers[0].imageIndex);
    EXPECT_EQ(raster.images[0].size(), source.pixels.size());
    EXPECT_EQ(raster.images[0][0][0], Color(255, 0, 0));
    EXPECT_EQ(raster.images[0][0][1], Color(0, 255, 0));
    EXPECT_EQ(raster.images[0][1][0], Color(0, 0, 255));
    EXPECT_EQ(raster.images[0][1][1], Color(12, 34, 56, 1));
    EXPECT_EQ(itemAt(raster, {5, 6}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {3, 5}), -1);
}

UNIT_TEST(MM8AppearanceRaster, AspectFitCentersAndSamplesNonIntegerPixelCenters) {
    Fixture source;
    const auto raster = mm8::rasterizeAppearanceScene(source.scene({100, 100}, {0, 0}), {});
    ASSERT_EQ(raster.images.size(), 1);
    EXPECT_EQ(raster.layers[0].position, Pointi(0, 102));
    EXPECT_EQ(raster.images[0].size(), Sizei(3, 3));
    EXPECT_EQ(raster.images[0][0][0], Color(255, 0, 0));
    EXPECT_EQ(raster.images[0][1][1], Color(255, 0, 0));
    EXPECT_EQ(raster.images[0][0][2], Color(0, 255, 0));
    EXPECT_EQ(raster.images[0][2][0], Color(0, 0, 255));
    EXPECT_EQ(raster.images[0][2][2], Color(12, 34, 56, 1));
    EXPECT_EQ(itemAt(raster, {2, 104}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {0, 101}), -1);
}

UNIT_TEST(MM8AppearanceRaster, DownsamplingAndExtremeAspectRatiosKeepBoundedVisiblePixels) {
    Fixture source;
    const auto down = mm8::rasterizeAppearanceScene(source.scene({346, 378}, {0, 0}), {});
    ASSERT_EQ(down.images.size(), 1);
    EXPECT_EQ(down.images[0].size(), Sizei(1, 1));
    EXPECT_EQ(down.layers[0].position, Pointi(0, 94));
    EXPECT_EQ(down.images[0][0][0], Color(12, 34, 56, 1));
    const auto wide = mm8::rasterizeAppearanceScene(source.scene({512, 1}, {0, 0}), {});
    ASSERT_EQ(wide.images.size(), 1);
    EXPECT_EQ(wide.images[0].size(), Sizei(1, 1));
    EXPECT_EQ(wide.layers[0].position, Pointi(0, 188));
    EXPECT_EQ(wide.images[0][0][0], Color(0, 255, 0));
    const auto tall = mm8::rasterizeAppearanceScene(source.scene({1, 512}, {0, 0}), {});
    ASSERT_EQ(tall.images.size(), 1);
    EXPECT_EQ(tall.images[0].size(), Sizei(1, 1));
    EXPECT_EQ(tall.layers[0].position, Pointi(86, 0));
    EXPECT_EQ(tall.images[0][0][0], Color(255, 0, 0));
}

UNIT_TEST(MM8AppearanceRaster, NegativeMarginsCropBeforeAllocationAndShareTheDrawnPickPixels) {
    Fixture source;
    auto scene = source.scene();
    std::get<mm8::AppearanceImageLayer>(scene.layers[1].content).position = {-1, -1};
    const auto raster = mm8::rasterizeAppearanceScene(scene, {});
    ASSERT_EQ(raster.images.size(), 2);
    EXPECT_EQ(raster.layers[1].position, Pointi(0, 0));
    EXPECT_EQ(raster.images[1].size(), Sizei(1, 1));
    EXPECT_EQ(raster.images[1][0][0], Color(12, 34, 56, 1));
    EXPECT_EQ(itemAt(raster, {0, 0}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {-1, 0}), -1);
}

UNIT_TEST(MM8AppearanceRaster, ACompletelyClippedItemOrBodyPoseRefusesWithoutAnInvisibleTarget) {
    Fixture source;
    for (int layer : {0, 1}) {
        auto scene = source.scene();
        std::get<mm8::AppearanceImageLayer>(scene.layers[layer].content).position = {4, 350};
        EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    }
    auto scene = source.scene();
    std::get<mm8::AppearanceImageLayer>(scene.layers[1].content).position = {4, 343};
    const auto raster = mm8::rasterizeAppearanceScene(scene, {});
    EXPECT_EQ(raster.images.back().height(), 1);
    EXPECT_EQ(itemAt(raster, {4, 343}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {4, 344}), -1);
}

UNIT_TEST(MM8AppearanceRaster, TransparentHolesAndExplicitRectanglesUseTheSameProjectedGeometry) {
    Fixture source;
    source.pixels[0][0] = Color();
    auto scene = source.scene();
    auto raster = mm8::rasterizeAppearanceScene(scene, {});
    EXPECT_EQ(itemAt(raster, {4, 5}), -1);
    std::get<mm8::AppearanceImageLayer>(scene.layers[1].content).rectangularHit = true;
    raster = mm8::rasterizeAppearanceScene(scene, {});
    EXPECT_EQ(itemAt(raster, {4, 5}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {6, 5}), -1);
}

UNIT_TEST(MM8AppearanceRaster, ThumbnailIconsKeepTheirProportionsAndWholeDeclaredTargets) {
    Fixture source;
    auto scene = source.scene();
    scene.layers[1].content = Recti(20, 30, 20, 20);
    const auto icon = RgbaImage::solid(Color(30, 40, 50), 10, 20);
    int calls = 0;
    const auto raster = mm8::rasterizeAppearanceScene(scene, [&](int id) -> RgbaImageView {
        EXPECT_EQ(id, source.item.nativeItem);
        ++calls;
        return icon;
    });
    EXPECT_EQ(calls, 1);
    ASSERT_EQ(raster.images.size(), 2);
    EXPECT_EQ(raster.layers[1].position, Pointi(25, 30));
    EXPECT_EQ(raster.images[1].size(), Sizei(10, 20));
    EXPECT_EQ(itemAt(raster, {20, 30}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {39, 49}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {40, 49}), -1);
}

UNIT_TEST(MM8AppearanceRaster, ThumbnailClippingDoesNotMoveTheIconOrRetainTargetsBelowTheFrame) {
    Fixture source;
    auto scene = source.scene();
    scene.layers[1].content = Recti(20, 330, 20, 30);
    const auto icon = RgbaImage::solid(Color(30, 40, 50), 10, 20);
    const auto raster = mm8::rasterizeAppearanceScene(scene, [&](int) -> RgbaImageView { return icon; });
    EXPECT_EQ(raster.layers[1].position, Pointi(22, 330));
    EXPECT_EQ(raster.images[1].size(), Sizei(15, 14));
    EXPECT_EQ(itemAt(raster, {20, 343}), source.item.inventoryIndex);
    EXPECT_EQ(itemAt(raster, {20, 344}), -1);
}

UNIT_TEST(MM8AppearanceRaster, SharedThumbnailTilesRetainEachOwnersDistinctDeclaredRectangle) {
    Fixture source;
    auto scene = source.scene();
    scene.layers[1].content = Recti(20, 30, 20, 20);
    auto second = scene.layers[1];
    second.content = Recti(10, 30, 40, 20);
    second.equipment->inventoryIndex = 42;
    scene.layers.push_back(second);
    const auto icon = RgbaImage::solid(Color(30, 40, 50), 2, 2);
    const auto raster = mm8::rasterizeAppearanceScene(scene, [&](int) -> RgbaImageView { return icon; });
    ASSERT_EQ(raster.images.size(), 2);
    EXPECT_EQ(raster.layers[1].imageIndex, raster.layers[2].imageIndex);
    EXPECT_EQ(itemAt(raster, {10, 30}), 42);
    EXPECT_EQ(itemAt(raster, {49, 49}), 42);
}

UNIT_TEST(MM8AppearanceRaster, MissingInvisibleOrOversizedNativeIconsAndMalformedScenesRefuse) {
    Fixture source;
    auto scene = source.scene();
    scene.layers[1].content = Recti(20, 30, 20, 20);
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, [](int) { return RgbaImageView(); }), Exception);
    const auto invisible = RgbaImage::solid(Color(), 2, 2);
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, [&](int) -> RgbaImageView { return invisible; }), Exception);
    const auto oversized = RgbaImage::solid(Color(1, 2, 3), 513, 1);
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, [&](int) -> RgbaImageView { return oversized; }), Exception);
    scene = source.scene();
    scene.canvas = {0, 378};
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    scene.canvas = {513, 378};
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    scene = source.scene();
    scene.layers.resize(1025, scene.layers[0]);
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    scene.layers.clear();
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
}

UNIT_TEST(MM8AppearanceRaster, OwnedProjectedPixelsSurviveTheLogicalProviderAndCanMoveToAnotherOwner) {
    std::optional<mm8::AppearanceRaster> retained;
    {
        Fixture source;
        retained = mm8::rasterizeAppearanceScene(source.scene(), {});
    }
    ASSERT_TRUE(retained);
    EXPECT_EQ(itemAt(*retained, {5, 6}), 29);
    auto layers = std::move(retained->layers);
    auto images = std::move(retained->images);
    std::vector<RgbaImageView> borrowed;
    for (const auto &image : images)
        borrowed.push_back(image);
    retained.reset();
    EXPECT_EQ(mm8::appearanceRasterItemAt(layers, borrowed, {5, 6}), 29);
}

UNIT_TEST(MM8AppearanceRaster, CreationCanRetainFeetBelowTheInventoryClipWithoutChangingInventoryPicking) {
    Fixture source;
    const auto scene = source.scene({173, 378}, {4, 350});
    EXPECT_THROW((void)mm8::rasterizeAppearanceScene(scene, {}), Exception);
    const auto raster = mm8::rasterizeAppearanceScene(scene, {}, Recti(Pointi(), mm8::appearancePaperdollCanvas));
    ASSERT_EQ(raster.layers.size(), 2);
    EXPECT_EQ(raster.layers[0].position, Pointi(4, 350));
    EXPECT_EQ(raster.images[0].size(), Sizei(2, 2));
    EXPECT_EQ(itemAt(raster, {4, 350}), -1); // Equipment input remains clipped to the inventory figure viewport.
}

UNIT_TEST(MM8AppearanceRaster, AlternateDrawingClipsMustStayNonemptyAndInsideTheNativeCanvas) {
    Fixture source;
    for (Recti clip : {Recti(), Recti(-1, 0, 173, 344), Recti(0, 0, 174, 378), Recti(0, 0, 173, 379)})
        EXPECT_THROW((void)mm8::rasterizeAppearanceScene(source.scene(), {}, clip), Exception);
}
