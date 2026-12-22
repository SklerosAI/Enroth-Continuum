#include <cstdio>
#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MapEnums.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"

constexpr int kDuneChestFront = 3153; // The front of chest 4 in Bracada Desert, south of a sand dune.
constexpr int kDuneChestLid = 3151; // The south side of the same chest's lid.

static void pointMouseAtHiddenFace(EngineController &game, int faceId) {
    // Moves the mouse to where the middle of an outdoor face would show if nothing stood in front of it.
    const Vec3f center = pOutdoor->faces[faceId].boundingBox.center();
    game.moveMouse(pCamera3D->Project(pCamera3D->ViewTransform(&center)).toInt());
    game.tick();
}

GAME_TEST(MM7FaceReach, DuneBetweenThePartyAndAChestBlocksSpaceAndClick) {
    // Space and a click opened a Bracada Desert chest through the sand dune in front of it.
    auto screenTape = tapes.screen();
    auto chestTape = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });

    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98); // South of the chest, with nothing in between.
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.goToGame();
    game.pointMouseAtFace(kDuneChestLid);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // The click reaches the world on the frame after it.
    game.goToGame();

    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22450, 15560, 244), 231); // Up the valley side north-east of the chest, the dune's toe in between.
    pointMouseAtHiddenFace(game, kDuneChestFront);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);

    EXPECT_EQ(screenTape, tape(SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_EQ(chestTape, tape(4, -1, 4, -1));
}

GAME_TEST(MM7FaceReach, ProbeDuneClick) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    for (int pitch : {0, -10, -20, -30, -40}) {
        game.goToGame();
        game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22450, 15560, 244), 231, pitch);
        game.tick();
        const Vec3f center = pOutdoor->faces[kDuneChestFront].boundingBox.center();
        const Pointi point = pCamera3D->Project(pCamera3D->ViewTransform(&center)).toInt();
        pointMouseAtHiddenFace(game, kDuneChestFront);
        const Vis_PIDAndDepth pick = engine->PickMouseForInteraction();
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        printf("PROBE dune pitch %d point %d %d viewport %d %d %d %d pick %d depth %.0f screen %d\n", pitch, point.x, point.y,
               pViewport.x, pViewport.y, pViewport.w, pViewport.h, static_cast<int>(pick.pid.id()), static_cast<float>(pick.depth),
               static_cast<int>(current_screen_type));
    }
    fflush(stdout);
    FAIL() << "TEMP probe";
}
