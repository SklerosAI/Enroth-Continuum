#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Graphics/Indoor.h"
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

GAME_TEST(MM6PartyFall, PartyOnASteepSlopeSlidesDownToTheFlatGround) {
    // A party put on a steep Paradise Valley slope slides down it without any input and comes to rest on the flat
    // ground at its foot.
    constexpr float slopeFoot = -5120; // The steep tile's west edge, where flat ground at height 160 begins.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("outa2.odm"), Vec3f(-4700, 10496, 659), 0); // Most of the way up the slope.
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto z = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();
    game.tick();
    const auto resting = [&] { return pParty->pos.x < slopeFoot && pParty->pos.z == 161; };
    for (int frame = 0; frame < 50 && !resting(); ++frame)
        game.tick();
    EXPECT_GT(x.front(), slopeFoot);
    EXPECT_LT(x.back(), slopeFoot);
    EXPECT_TRUE(x.adjacentDeltas().filter([](float delta) { return delta >= 0; }).empty());
    EXPECT_LE(z.max(), 659);
    EXPECT_EQ(z.back(), 161);
}

GAME_TEST(MM6PartyFall, WalkingDownALongRampDoesNotHurtTheParty) {
    // Walking down a long ramp in the Silver Helm Outpost hurt the party at its foot as if it had fallen from the top.
    constexpr float rampFoot = 256; // Where the flat floor west of the ramp begins.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    engine->config->debug.NoActors.setValue(true);
    engine->config->settings.AlwaysRun.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("d07.blv"), Vec3f(3100, 3072, 712), 180); // The top of the ramp, facing down it.
    auto z = tapes.custom([] { return pParty->pos.z; });
    auto hp = charTapes.hps();
    test.startTaping();
    game.tick();
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    game.pressKey(forward);
    for (int frame = 0; frame < 100 && pParty->pos.x > rampFoot - pParty->radius; ++frame)
        game.tick();
    game.releaseKey(forward);
    game.tick(); // Fall damage lands on the frame after the party touches the floor.
    EXPECT_LT(pParty->pos.x, rampFoot - pParty->radius);
    EXPECT_GT(z.front() - z.back(), 512); // Further down than a fall can drop the party unhurt.
    EXPECT_EQ(hp.size(), 1);
}

GAME_TEST(MM6PartyFall, SteppingOntoGhariksForgeRampPlateStopsTheFloorBurning) {
    // Walking onto the cool plate on the ramp in Gharik's Forge left the floor burning.
    startNewGameThroughInput(game);
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->settings.AlwaysRun.setValue(false);
    const MapId forge = pMapTable->GetMapInfo("d18.blv");
    game.teleportTo(forge, Vec3f(-2688, 1216, 1153), 270); // The shipped entrance.
    game.goToGame();
    game.teleportTo(forge, Vec3f(5500, 600, -2047), 270); // The flat ledge north of the ramp plate.
    MM6MapByteState(pIndoor->mm6DeltaBytes).set(105, 1); // The forge is burning after touching a hot plate.

    auto burning = tapes.custom([] { return MM6MapByteState(pIndoor->mm6DeltaBytes).compare(105, 1); });
    auto floor = tapes.custom([] { return pParty->floor_face_id; });
    test.startTaping();
    game.tick();
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    game.pressKey(forward);
    for (int frame = 0; frame < 10 && pParty->pos.y > 460; ++frame)
        game.tick();
    game.releaseKey(forward);
    for (int frame = 0; frame < 10 && floor.back() != 1185; ++frame)
        game.tick(); // The party drops from the ledge onto the plate.
    test.stopTaping();

    EXPECT_EQ(floor, tape(1110, 1185));
    EXPECT_EQ(burning, tape(true, false));
}
