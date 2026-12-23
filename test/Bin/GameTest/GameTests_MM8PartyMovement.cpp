#include <array>
#include <functional>
#include <initializer_list>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/ScopeGuard.h"

constexpr Vec3f kOpenField(4400, 20736, 1); // Flat Shadowspire ground with no model or decoration nearby.
constexpr Vec3f kRidgePlateau(11520, 4608, 1281); // Flat Shadowspire ground west of the Vampire Crypt's entrance.
constexpr Vec3f kBelowRidge(13100, 4352, 1281); // Flat ground east of the crypt's entrance, short of a steep ridge.
constexpr Vec3f kOnRidge(13700, 4160, 2251); // Most of the way up the ridge's steep west face.
constexpr float kRidgeFoot = 13312; // Where the ridge's steep tiles begin.
constexpr Vec3f kHallFloor(600, 10240, -1983); // Plane of Earth, the hall floor beside the bridge.
constexpr Vec3f kFacingTheHallWall(2000, 10240, -1983);
constexpr float kHallWall = 2240;
constexpr Vec3f kFacingTheTombWall(19336, 13916, 1); // Ravenshore, north of the Tomb of Lord Brinne's entrance.
constexpr float kTombWall = 13616;
constexpr Vec3f kBeforeTheEastPad(10112, 4488, 737); // Dagger Wound, in front of the east teleporter pad.

struct KeyStep {
    InputAction action;
    float forward = 0; // Expected move along X.
    float left = 0; // Expected move along Y.
    int yaw = 0; // Expected yaw afterwards.
};

struct Ledge {
    const char *map = nullptr;
    Vec3f start;
    int topFace = 0;
    int bottomFace = 0;
    float bottomZ = 0;
    int hpLost = 0;
};

static void beginMovement(EngineController &game) {
    // A new hero on Dagger Wound. Monsters stay out of the way.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoActors.setValue(true);
}

static void holdKey(EngineController &game, InputAction action, int frames) {
    // Holds a key for the given number of frames, then lets go for one frame.
    const PlatformKey key = keyboardActionMapping->keyFor(action);
    game.pressKey(key);
    game.tick(frames);
    game.releaseKey(key);
    game.tick();
}

static void walkUntil(EngineController &game, const std::function<bool()> &arrived) {
    // Holds the forward key until the party gets where the check says.
    const PlatformKey key = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    game.pressKey(key);
    for (int frame = 0; frame < 100 && !arrived(); ++frame)
        game.tick();
    game.releaseKey(key);
    ASSERT_TRUE(arrived());
    game.tick();
}

static void checkKeyStep(EngineController &game, CommonTapeRecorder &tapes, MapId map, Vec3f start,
                         const KeyStep &step) {
    // Half a second of one key from the same spot, facing positive X.
    game.teleportTo(map, start, 0);
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto y = tapes.custom([] { return pParty->pos.y; });
    auto yaw = tapes.custom([] { return pParty->_viewYaw; });
    game.tick();
    holdKey(game, step.action, 5);
    EXPECT_EQ(x.delta(), step.forward);
    EXPECT_EQ(y.delta(), step.left);
    EXPECT_EQ(yaw.back(), step.yaw);
    EXPECT_EQ(x.size() + y.size() + yaw.size(), 8); // One of the three changes on each of the five held frames.
}

static void checkJump(EngineController &game, CommonTapeRecorder &tapes, int apex) {
    // One jump from where the party stands, until it is back on the ground.
    auto z = tapes.custom([] { return pParty->pos.z; });
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_JUMP));
    game.tick();
    for (int frame = 0; frame < 20 && pParty->pos.z > z.front(); ++frame)
        game.tick();
    EXPECT_EQ(static_cast<int>(z.max() - z.front()), apex);
    EXPECT_EQ(z.back(), z.front());
}

GAME_TEST(MM8PartyMovement, OutdoorKeysMoveAndTurnThePartyAtNativeSpeeds) {
    // Half a second of each movement key on flat outdoor ground. Running doubles the forward and turning speeds but not
    // the backward one, and a strafe moves at half the walk speed.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    game.teleportTo(shadowspire, kOpenField, 0);
    game.goToGame();
    test.startTaping();
    for (bool alwaysRun : {true, false}) {
        engine->config->settings.AlwaysRun.setValue(alwaysRun);
        const int turn = alwaysRun ? 512 : 256;
        const std::array<KeyStep, 6> steps = {{
            {INPUT_ACTION_MOVE_FORWARD, alwaysRun ? 384.0f : 192.0f, 0, 0},
            {INPUT_ACTION_MOVE_BACKWARDS, -192, 0, 0},
            {INPUT_ACTION_STRAFE_LEFT, 0, 96, 0},
            {INPUT_ACTION_STRAFE_RIGHT, 0, -96, 0},
            {INPUT_ACTION_TURN_LEFT, 0, 0, turn},
            {INPUT_ACTION_TURN_RIGHT, 0, 0, 2048 - turn},
        }};
        for (const KeyStep &step : steps)
            ASSERT_NO_FATAL_FAILURE(checkKeyStep(game, tapes, shadowspire, kOpenField, step));
    }
}

GAME_TEST(MM8PartyMovement, IndoorKeysMoveAndTurnThePartyAtNativeSpeeds) {
    // Half a second of each movement key on a flat indoor floor. Indoors every frame's move stops half a unit short of
    // where it would end, so five frames cover two and a half units less than outdoors.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    const MapId earth = pMapTable->GetMapInfo("eleme.blv");
    game.teleportTo(earth, kHallFloor, 0);
    game.goToGame();
    test.startTaping();
    for (bool alwaysRun : {true, false}) {
        engine->config->settings.AlwaysRun.setValue(alwaysRun);
        const int turn = alwaysRun ? 512 : 256;
        const std::array<KeyStep, 6> steps = {{
            {INPUT_ACTION_MOVE_FORWARD, alwaysRun ? 381.5f : 189.5f, 0, 0},
            {INPUT_ACTION_MOVE_BACKWARDS, -189.5f, 0, 0},
            {INPUT_ACTION_STRAFE_LEFT, 0, 93.5f, 0},
            {INPUT_ACTION_STRAFE_RIGHT, 0, -93.5f, 0},
            {INPUT_ACTION_TURN_LEFT, 0, 0, turn},
            {INPUT_ACTION_TURN_RIGHT, 0, 0, 2048 - turn},
        }};
        for (const KeyStep &step : steps)
            ASSERT_NO_FATAL_FAILURE(checkKeyStep(game, tapes, earth, kHallFloor, step));
    }
}

GAME_TEST(MM8PartyMovement, SteppingOntoAbandonedTempleRampPlateMovesTheDoors) {
    // The Abandoned Temple's ramp plate left the doors alone until the party reached the flat top of the ramp.
    auto &rampPlates = engine->config->gameplay.FixIndoorRampPlates;
    const bool initial = rampPlates.value();
    MM_AT_SCOPE_EXIT(rampPlates.setValue(initial));
    constexpr std::array doorIds = {94, 95, 96, 97, 98, 99};
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        rampPlates.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(beginMovement(game));
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        engine->config->settings.AlwaysRun.setValue(false);
        const MapId temple = pMapTable->GetMapInfo("d05.blv");
        ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, temple));
        game.teleportTo(temple, Vec3f(-430, -512, 33), 0); // The flat floor west of the ramp plate.

        const auto allDoorsOpen = [&] {
            return std::ranges::all_of(doorIds, [](int id) {
                return std::ranges::find(pIndoor->doors, id, &BLVDoor::doorId)->state == DOOR_OPEN;
            });
        };
        for (int id : doorIds)
            switchDoorAnimation(id, DOOR_ACTION_OPEN); // The door positions after stepping on each of the six opening plates.
        for (int frame = 0; frame < 100 && !allDoorsOpen(); ++frame)
            game.tick();
        ASSERT_TRUE(allDoorsOpen());

        auto doors = tapes.doorStates({94, 95, 96, 97, 98, 99});
        auto floor = tapes.custom([] { return pParty->floor_face_id; });
        auto x = tapes.custom([] { return pParty->pos.x; });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, [&] { return pParty->pos.x >= -242; }));
        test.stopTaping();

        EXPECT_EQ(floor, fixed ? tape(1, 2) : tape(1));
        EXPECT_LT(x.max(), -128); // The flat plate on top starts here.
        const std::initializer_list<DoorState> open = {DOOR_OPEN, DOOR_OPEN, DOOR_OPEN, DOOR_OPEN, DOOR_OPEN, DOOR_OPEN};
        EXPECT_EQ(doors, fixed ? tape(open, {DOOR_CLOSING, DOOR_CLOSING, DOOR_CLOSING, DOOR_CLOSING, DOOR_CLOSING, DOOR_CLOSING}) : tape(open));
    }
}

GAME_TEST(MM8PartyMovement, AShallowPlaneOfEarthRampCountsAsGrounded) {
    // The party could walk down this Plane of Earth ramp without the ramp registering as its floor.
    auto &groundSlope = engine->config->gameplay.FixIndoorGroundSlope;
    auto &rampPlates = engine->config->gameplay.FixIndoorRampPlates;
    const bool initialGroundSlope = groundSlope.value();
    const bool initialRampPlates = rampPlates.value();
    MM_AT_SCOPE_EXIT(groundSlope.setValue(initialGroundSlope); rampPlates.setValue(initialRampPlates));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        groundSlope.setValue(fixed);
        rampPlates.setValue(false);
        ASSERT_NO_FATAL_FAILURE(beginMovement(game));
        engine->config->settings.AlwaysRun.setValue(false);
        const MapId earth = pMapTable->GetMapInfo("eleme.blv");
        game.teleportTo(earth, Vec3f(0, 0, 49), 90); // The shipped entrance.
        game.goToGame();
        game.teleportTo(earth, Vec3f(2100, 560, 312), 180); // On the gentler ramp east of the one under test.

        auto floor = tapes.custom([] { return pParty->floor_face_id; });
        auto hp = charTapes.hps();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, [&] { return pParty->pos.x <= 1900; }));
        test.stopTaping();

        EXPECT_EQ(floor, fixed ? tape(120, 119) : tape(0, 120));
        EXPECT_EQ(hp.size(), 1u);
    }
}

GAME_TEST(MM8PartyMovement, JumpOutdoorsRisesAndLandsWhereItLeft) {
    // A jump from flat outdoor ground rises a little over the party's own height and comes back down onto the ground.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), kRidgePlateau, 0);
    game.goToGame();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(checkJump(game, tapes, 68));
}

GAME_TEST(MM8PartyMovement, JumpIndoorsRisesAndLandsWhereItLeft) {
    // A jump from a flat indoor floor rises a little less than outdoors and comes back down onto the floor.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("eleme.blv"), kHallFloor, 0);
    game.goToGame();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(checkJump(game, tapes, 65));
}

GAME_TEST(MM8PartyMovement, FallingFromAnOgreFortressPlatformIsSafeAndFromTheBridgeHurts) {
    // Walking off a platform in the Ogre Fortress drops the party less than the safe height and doesn't hurt it.
    // Walking off the Plane of Earth's bridge drops it further than that and hurts it once on landing, by 7 of the
    // hero's 35 hit points.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    engine->config->settings.AlwaysRun.setValue(false);
    const std::array<Ledge, 2> ledges = {{
        {"d12.blv", Vec3f(-10992, 2008, -847), 656, 475, -1232, 0},
        {"eleme.blv", Vec3f(1280, 10624, -1343), 2399, 2284, -1984, 7},
    }};
    test.startTaping();
    for (const Ledge &ledge : ledges) {
        game.teleportTo(pMapTable->GetMapInfo(ledge.map), ledge.start, 270);
        game.goToGame();
        auto floor = tapes.custom([] { return pParty->floor_face_id; });
        auto hp = tapes.totalHp();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, [&] { return pParty->pos.z < ledge.start.z - 100; }));
        for (int frame = 0; frame < 30 && pParty->pos.z > ledge.bottomZ + 2; ++frame)
            game.tick();
        game.tick(); // Fall damage lands on the frame after the party touches the floor.
        EXPECT_EQ(floor.frontBack(), tape(ledge.topFace, ledge.bottomFace));
        const auto drops = hp.adjacentDeltas().filter([](int delta) { return delta < 0; });
        EXPECT_EQ(drops.size(), ledge.hpLost ? 1 : 0);
        EXPECT_EQ(drops.count(-ledge.hpLost), drops.size());
    }
}

GAME_TEST(MM8PartyMovement, WalkingDownALongRampDoesNotHurtTheParty) {
    // Walking down a long ramp in d24 hurt the party at its foot as if it had fallen from the top.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    engine->config->settings.AlwaysRun.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(832, 860, 47), 270); // The top of the ramp, facing down it.
    game.goToGame();
    auto z = tapes.custom([] { return pParty->pos.z; });
    auto hp = tapes.totalHp();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, [] { return pParty->floor_face_id == 39; })); // The flat floor at its foot.
    game.tick(); // Fall damage lands on the frame after the party touches the floor.
    EXPECT_GT(z.front() - z.back(), 512); // Further down than a fall can drop the party unhurt.
    EXPECT_EQ(hp.size(), 1);
}

GAME_TEST(MM8PartyMovement, OutdoorWallStopsTheParty) {
    // Running at the north wall of the Tomb of Lord Brinne's entrance stops the party one party radius short of it.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), kFacingTheTombWall, 270);
    game.goToGame();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto y = tapes.custom([] { return pParty->pos.y; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(holdKey(game, INPUT_ACTION_MOVE_FORWARD, 5));
    EXPECT_NEAR(y.back(), kTombWall + pParty->radius, 1);
    EXPECT_EQ(y.min(), y.back());
    EXPECT_EQ(x.size(), 1);
}

GAME_TEST(MM8PartyMovement, IndoorWallStopsTheParty) {
    // Running at the end wall of the Plane of Earth's hall stops the party one party radius short of it.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("eleme.blv"), kFacingTheHallWall, 0);
    game.goToGame();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto y = tapes.custom([] { return pParty->pos.y; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(holdKey(game, INPUT_ACTION_MOVE_FORWARD, 5));
    EXPECT_NEAR(x.back(), kHallWall - pParty->radius, 1);
    EXPECT_EQ(x.max(), x.back());
    EXPECT_EQ(y.size(), 1);
}

GAME_TEST(MM8PartyMovement, SteepRidgeStopsAnUphillRun) {
    // Running at a steep ridge stops the party at the ridge's foot. It keeps standing on the flat ground there while
    // the key is held.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), kBelowRidge, 0);
    game.goToGame();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto z = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(holdKey(game, INPUT_ACTION_MOVE_FORWARD, 5)); // Two frames reach the foot.
    EXPECT_EQ(x.size(), 3);
    EXPECT_LT(x.back(), kRidgeFoot);
    EXPECT_GT(x.back(), kRidgeFoot - 78); // No more than one running frame short of it.
    EXPECT_EQ(z, tape(kBelowRidge.z));
}

GAME_TEST(MM8PartyMovement, PartyOnASteepRidgeSlidesDownToTheFlatGround) {
    // A party put on a steep ridge slides down it without any input and comes to rest on the flat ground at its foot.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), kOnRidge, 0);
    game.goToGame();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto z = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();
    game.tick();
    const auto resting = [] { return pParty->pos.x < kRidgeFoot && pParty->pos.z == kBelowRidge.z; };
    for (int frame = 0; frame < 200 && !resting(); ++frame)
        game.tick();
    EXPECT_GT(x.front(), kRidgeFoot);
    EXPECT_LT(x.back(), kRidgeFoot);
    EXPECT_TRUE(x.adjacentDeltas().filter([](float delta) { return delta >= 0; }).empty());
    EXPECT_LE(z.max(), kOnRidge.z);
    EXPECT_EQ(z.back(), kBelowRidge.z);
}

GAME_TEST(MM8PartyMovement, RunningUphillOnTheRidgeLosesLessGroundWithClimbBetter) {
    // The downhill push on a steep ridge could overcome the party's uphill run.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    const MapId map = pMapTable->GetMapInfo("out06.odm");
    const bool previous = engine->config->gameplay.FixSteepSlopeClimbing.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixSteepSlopeClimbing.setValue(previous); });
    auto position = tapes.custom([] { return pParty->pos.x; });
    std::array<float, 2> movement{};
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixSteepSlopeClimbing.setValue(fixed);
        pParty->velocity = {};
        game.teleportTo(map, kOnRidge, 0);
        test.startTaping();
        game.tick();
        ASSERT_TRUE(pOutdoor->pTerrain.isSlopeTooHighByPos(pParty->pos));
        const float start = position.back();
        const auto forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
        game.pressKey(forward);
        game.tick();
        game.releaseKey(forward);
        movement[fixed] = position.back() - start;
        test.stopTaping();
        game.tick();
    }
    EXPECT_LT(movement[false], 0);
    EXPECT_GT(movement[true], movement[false]);
}

GAME_TEST(MM8PartyMovement, WalkingOntoDaggerWoundPadSendsThePartyAcrossTheIsland) {
    // Dagger Wound's east teleporter pad is a pressure plate. Walking onto it moves the party to the pad's landing
    // point in the west of the island without leaving the map.
    ASSERT_NO_FATAL_FAILURE(beginMovement(game));
    const MapId daggerWound = pMapTable->GetMapInfo("out01.odm");
    game.teleportTo(daggerWound, kBeforeTheEastPad, 90);
    auto map = tapes.map();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto y = tapes.custom([] { return pParty->pos.y; });
    auto west = tapes.custom([] { return pParty->pos.x < 0; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, [] { return pParty->pos.x < 0; }));
    EXPECT_EQ(map, tape(daggerWound));
    EXPECT_EQ(west, tape(false, true));
    EXPECT_EQ(x.back(), -480);
    EXPECT_EQ(y.back(), 5432);
}
