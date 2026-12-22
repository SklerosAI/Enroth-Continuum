#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "Io/KeyboardActionMapping.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

GAME_TEST(MM6PartyMovement, OutdoorStrafeMovesAtHalfTheWalkSpeed) {
    // An outdoor strafe moved the party at three quarters of the walk speed. MM6.exe strafes outdoors at half of it, as
    // it does indoors. The forward walk shows the walk speed itself didn't change.
    constexpr Vec3f openField(9344, 15616, 97); // Flat New Sorpigal ground with no model or decoration nearby.
    struct Step {
        InputAction action;
        Vec2f move;
    };
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    engine->config->debug.NoActors.setValue(true);
    engine->config->settings.AlwaysRun.setValue(false);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    test.startTaping();
    for (const Step &step : {Step{INPUT_ACTION_MOVE_FORWARD, Vec2f(192, 0)}, Step{INPUT_ACTION_STRAFE_LEFT, Vec2f(0, 96)}}) {
        game.teleportTo(oute3, openField, 0);
        auto xy = tapes.custom([] { return pParty->pos.xy(); });
        game.tick();
        const PlatformKey key = keyboardActionMapping->keyFor(step.action);
        game.pressKey(key);
        game.tick(5);
        game.releaseKey(key);
        game.tick();
        EXPECT_EQ(xy.back() - xy.front(), step.move);
    }
}
