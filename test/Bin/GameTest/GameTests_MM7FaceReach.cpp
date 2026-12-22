#include <cstdio>
#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"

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

    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22576, 15536, 0), 220); // North of the dune, facing the chest.
    pointMouseAtHiddenFace(game, kDuneChestFront);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_EQ(chestTape, tape(-1, 4, -1, 4, -1));
}

GAME_TEST(MM7FaceReach, ProbeDune) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98);
    for (int f : {kDuneChestFront, kDuneChestLid}) {
        const auto &b = pOutdoor->faces[f].boundingBox;
        printf("PROBE dune face %d min %.0f %.0f %.0f max %.0f %.0f %.0f normal %.2f %.2f %.2f\n", f, b.x1, b.y1, b.z1, b.x2, b.y2, b.z2,
               pOutdoor->faces[f].facePlane.normal.x, pOutdoor->faces[f].facePlane.normal.y, pOutdoor->faces[f].facePlane.normal.z);
    }
    const Vec3f c = pOutdoor->faces[kDuneChestFront].boundingBox.center();
    for (int dy = 2048; dy >= -2048; dy -= 256) {
        printf("PROBE dune y %6.0f:", c.y + dy);
        for (int dx = -2048; dx <= 2048; dx += 256)
            printf(" %5.0f", pOutdoor->pTerrain.heightByPos(Vec3f(c.x + dx, c.y + dy, 0)));
        printf("\n");
    }
    printf("PROBE dune party %.0f %.0f %.0f eye %.0f\n", pParty->pos.x, pParty->pos.y, pParty->pos.z, static_cast<float>(pParty->eyeLevel));
    fflush(stdout);
}
