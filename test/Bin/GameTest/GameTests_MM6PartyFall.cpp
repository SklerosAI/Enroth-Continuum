#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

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

GAME_TEST(MM6PartyFall, LongFallIsMeasuredBelowTheGround) {
    // A long fall hurt the party for the height down to the ground it landed on. MM6.exe measures it down to where the
    // last frame of the fall left the party, below the ground.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const Vec3f ground = pParty->pos;
    auto hpTape = charTapes.hps();
    auto zTape = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();

    game.teleportTo(engine->_currentLoadedMapId, ground + Vec3f(0, 0, 2000), 0); // High above where the game starts.
    game.tick(17); // The party falls and lands.

    EXPECT_EQ(hpTape, tape({42, 22, 20, 20}, {8, 5, 3, 3}));
    EXPECT_EQ(zTape.back(), ground.z);
}

GAME_TEST(MM6PartyFall, FallOntoAHillsideLandsOnTheNextFrame) {
    // A party falling onto a hillside it walked up landed on the slope at once. MM6.exe lands a party only on the floor
    // it stood over at the start of the frame, so it is left below the slope for a frame, and lands with the fall
    // measured down to there.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    auto hpTape = charTapes.hps();
    auto zTape = tapes.custom([] { return static_cast<int>(pParty->pos.z); });
    test.startTaping();

    game.teleportTo(oute3, Vec3f(-13188, 16096, 2400), 0); // High above a steep hillside in the north west of New Sorpigal, facing up it.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(11); // The party falls onto the hillside and lands.
    game.releaseKey(PlatformKey::KEY_UP);

    EXPECT_EQ(hpTape, tape({42, 22, 20, 20}, {29, 16, 14, 14}));
    EXPECT_CONTAINS(zTape, 1552); // Below the hillside, whose ground there is at 1651.
    EXPECT_EQ(zTape.back(), 1652);
}
