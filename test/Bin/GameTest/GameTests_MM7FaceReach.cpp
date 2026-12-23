#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/MapEnums.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"

constexpr int kDuneChestFront = 3153; // The front of chest 4 in Bracada Desert, south of a sand dune.
constexpr int kDuneChestLid = 3151; // The south side of the same chest's lid.

GAME_TEST(MM7FaceReach, DuneBetweenThePartyAndAChestBlocksSpaceAndClick) {
    // Space and a click opened a Bracada Desert chest through the sand dune in front of it.
    auto screenTape = tapes.screen();
    auto chestTape = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });

    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98); // South of the chest, with nothing in between.
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.goToGame();
    game.pointMouseAtFace(kDuneChestLid);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // The click reaches the world on the frame after it.
    game.goToGame();

    for (bool terrainCheck : {true, false}) {
        engine->config->gameplay.FixFaceTerrainReach.setValue(terrainCheck);
        game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22450, 15560, 244), 231, -47);
        game.pointMouseAtFace(kDuneChestFront);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        EXPECT_EQ(chestTape.back(), terrainCheck ? -1 : 4);
        game.goToGame();
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        EXPECT_EQ(chestTape.back(), terrainCheck ? -1 : 4);
        game.goToGame();
    }

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_EQ(chestTape, tape(-1, 4, -1, 4, -1, 4, -1, 4, -1));
}
