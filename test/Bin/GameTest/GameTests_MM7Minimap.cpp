#include "Testing/Game/GameTest.h"
#include "WorldMapForTest.h"

#include "Engine/Graphics/Viewport.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"

#include "GUI/GUIButton.h"

#include "Library/Color/ColorTable.h"

static void clickZoomIn(EngineController &game) {
    game.pressAndReleaseButton(BUTTON_LEFT, pBtn_ZoomIn->rect.center());
    game.tick();
}

GAME_TEST(MM7Minimap, IndoorZoomStartsOverOnEveryMapLoad) {
    // The minimap opened Castle Harmondale at the zoom the party had last used indoors. Every indoor map load starts at
    // the indoor default, and outdoor maps keep the zoom the party left them with.
    auto zoom = tapes.custom([] { return viewparams->uMinimapZoom; });
    game.startNewGame();
    test.startTaping();
    clickZoomIn(game);
    clickZoomIn(game);
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(-5100, 2100, 0), 0);
    clickZoomIn(game);
    game.teleportTo(MAP_HARMONDALE, Vec3f(), 0);
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(-5100, 2100, 0), 0);
    EXPECT_EQ(zoom, tape(1024, 2048, 1024, 2048, 1024));
}

GAME_TEST(MM7MapBook, WorldMapMarksEmeraldIsland) {
    // The map book's world map tab turns the book to the Town Portal map, with the party's arrow on Emerald Island, and
    // back to the local map. Emerald Island has no town on the map, so nothing lights up.
    game.startNewGame();
    game.teleportTo(MAP_EMERALD_ISLAND, pParty->pos, 0);
    auto quads = tapes.hudQuads();
    auto screen = tapes.screen();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    for (int press = 0; press < 2; ++press) {
        game.pressGuiButton("MapBook_WorldMap");
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();

    EXPECT_EQ(screen, tape(SCREEN_BOOKS, SCREEN_GAME));
    EXPECT_EQ(mapBookPages(quads, "sbmap"), "lwl-");
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"townport", {8, 8}}));
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"tab-an-3a", {416, 84}}));
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"mapdir8", {35, 138}, colorTable.Red}));
    EXPECT_TRUE(quads.flatten().contains(DrawnQuad{"tab-an-3b", {405, 84}})); // The tab at rest on the local map.
    EXPECT_FALSE(quads.flatten().contains([](const DrawnQuad &quad) { return quad.texture.starts_with("tp"); }));
}

GAME_TEST(MM7MapBook, WorldMapMarksTheRegionCastleHarmondaleOpensOnto) {
    // In a dungeon the world map lights the region that the dungeon's exit leads to, and puts the party's arrow there.
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(-5100, 2100, 0), 0);
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.pressGuiButton("MapBook_WorldMap");
    game.tick();

    EXPECT_EQ(mapBookPages(quads, "sbmap"), "lw");
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"tpharmndy", {260, 206}}));
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"mapdir8", {297, 230}, colorTable.Red}));
}
