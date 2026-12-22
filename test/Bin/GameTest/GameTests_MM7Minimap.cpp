#include "Testing/Game/GameTest.h"

#include "Engine/Graphics/Viewport.h"
#include "Engine/MapEnums.h"

#include "GUI/GUIButton.h"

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
    EXPECT_EQ(zoom, tape(512, 1024, 2048, 1024, 2048, 1024));
}
