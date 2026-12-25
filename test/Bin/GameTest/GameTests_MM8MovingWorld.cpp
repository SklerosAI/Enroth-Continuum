#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8LatchTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Tables/MapTable.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Exception.h"

constexpr int kLiftDoor = 71; // The lift in the Plane of Earth's shaft, raised in the shipped map.
constexpr int kLiftEvent = 71; // The lift's own floor, a plate that sends it the other way.
constexpr float kLiftStep = 10; // The lift moves 7.5 a frame and the party catches up on the next one.
constexpr int kSprayEvent = 111; // Abandoned Temple plates that fire four Poison Sprays at the party.
constexpr std::array<int, 4> kTempleWalls = {110, 111, 112, 113};
constexpr MonsterId kYoungCouatl = static_cast<MonsterId>(7); // One of the monsters in the temple's trap room.

static void beginMovingWorld(EngineController &game) {
    // A new hero on Dagger Wound. Monsters stay out of the way.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoActors.setValue(true);
}

static const BLVDoor &door(int doorId) {
    const auto result = std::ranges::find(pIndoor->doors, static_cast<uint32_t>(doorId), &BLVDoor::doorId);
    if (result == pIndoor->doors.end())
        throw Exception("No door {} in the current map", doorId);
    return *result;
}

static bool moving(int doorId) {
    return door(doorId).state == DOOR_OPENING || door(doorId).state == DOOR_CLOSING;
}

static void waitForDoor(EngineController &game, int doorId) {
    for (int frame = 0; frame < 300 && moving(doorId); ++frame)
        game.tick();
    ASSERT_FALSE(moving(doorId));
}

static float doorHeight(int doorId) {
    // Where the door's first vertex is drawn now. A lift's vertices are the corners of its floor.
    return pIndoor->vertices[door(doorId).pVertexIDs[0]].z;
}

static int doorTravel(int doorId) {
    // How far the door has moved from its closed position.
    const BLVDoor &result = door(doorId);
    return static_cast<int>(std::lround(result.moveLength - dot(result.direction, pIndoor->vertices[result.pVertexIDs[0]] - result.offsets[0])));
}

static int plateFloor(int eventId) {
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId == eventId && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f)
            return faceId;
    }
    throw Exception("No plate floor runs event {}", eventId);
}

static bool onEventPlate(int eventId) {
    if (pParty->floor_face_id < 0)
        return false;
    const BLVFace &face = pIndoor->faces[pParty->floor_face_id];
    return face.eventId == eventId && face.Pressure_Plate();
}

static int sprayCount() {
    return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID && object.spriteId == SPRITE_SPELL_WATER_POISON_SPRAY;
    });
}

static bool sprayInFlight() {
    return sprayCount() > 0;
}

static bool overEventPlate(const Actor &actor, int eventId) {
    // Whether the floor under the actor is a plate running the event, wherever the actor is above it.
    int sector = pIndoor->GetSector(actor.pos);
    int faceId = -1;
    GetIndoorFloorZ(actor.pos, &sector, &faceId);
    return faceId >= 0 && pIndoor->faces[faceId].eventId == eventId && pIndoor->faces[faceId].Pressure_Plate();
}

static void walkUntil(EngineController &game, InputAction action, const std::function<bool()> &arrived) {
    // Holds a movement key until the party gets where the check says.
    const PlatformKey key = keyboardActionMapping->keyFor(action);
    game.pressKey(key);
    for (int frame = 0; frame < 100 && !arrived(); ++frame)
        game.tick();
    game.releaseKey(key);
    ASSERT_TRUE(arrived());
    game.tick();
}

GAME_TEST(MM8MovingWorld, PlaneOfEarthLiftCarriesThePartyDownTheShaftAndBackUp) {
    // The lift in the Plane of Earth goes down when the party steps onto it at the top and back up when the party steps
    // onto it at the bottom. The party rides it all the way both times, and nobody takes fall damage.
    ASSERT_NO_FATAL_FAILURE(beginMovingWorld(game));
    const MapId earth = pMapTable->GetMapInfo("eleme.blv");
    game.teleportTo(earth, Vec3f(1280, 9536, -959), 90); // On the floor south of the raised lift, facing it.
    game.goToGame();
    const float middle = indoorFaceCenter(plateFloor(kLiftEvent)).y;
    auto lift = tapes.doorState(kLiftDoor);
    auto height = tapes.custom([] {
        if (moving(kLiftDoor))
            return std::optional<int>();
        return std::optional<int>(static_cast<int>(std::lround(doorHeight(kLiftDoor))));
    });
    auto onLift = tapes.custom([] { return onEventPlate(kLiftEvent); });
    auto riding = tapes.custom([] {
        if (!moving(kLiftDoor))
            return std::optional<bool>();
        return std::optional<bool>(onEventPlate(kLiftEvent) && std::abs(pParty->pos.z - doorHeight(kLiftDoor)) < kLiftStep);
    });
    auto hp = tapes.totalHp();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_FORWARD, [=] { return pParty->pos.y >= middle; }));
    ASSERT_NO_FATAL_FAILURE(waitForDoor(game, kLiftDoor)); // The lift goes down the shaft.
    const auto offTheLift = [] { return pParty->pos.y >= 10016; }; // On the floor north of the shaft's foot.
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_FORWARD, offTheLift));
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_BACKWARDS, [=] { return pParty->pos.y <= middle; }));
    ASSERT_NO_FATAL_FAILURE(waitForDoor(game, kLiftDoor)); // The lift comes back up.
    test.stopTaping();
    EXPECT_EQ(lift, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN, DOOR_CLOSING, DOOR_CLOSED));
    EXPECT_EQ(height, tape<std::optional<int>>(-960, std::nullopt, -1976, std::nullopt, -960));
    EXPECT_EQ(onLift, tape(false, true, false, true));
    EXPECT_EQ(riding, tape<std::optional<bool>>(std::nullopt, true, std::nullopt, true, std::nullopt));
    EXPECT_EQ(hp.size(), 1);
}

GAME_TEST(MM8MovingWorld, ArenaPlatformsRiseAndSinkOnTheirOwnTimers) {
    // The Arena's six platforms rise and sink on their own timers while the party stands still. A timer that fires while
    // its platform is still moving leaves the platform alone.
    ASSERT_NO_FATAL_FAILURE(beginMovingWorld(game));
    const auto &route = mm8::travelRules().routes[15]; // The Ravenshore stable's Arena route.
    const MapId arena = pMapTable->GetMapInfo("d42.blv");
    ASSERT_EQ(route.map, std::to_underlying(arena));
    game.teleportTo(arena, Vec3f(route.pos.x, route.pos.y, route.pos.z), 0); // Where the stable's route puts the party.
    game.goToGame();
    auto platform = tapes.doorState(3);
    auto height = tapes.custom([] { return static_cast<int>(std::lround(doorHeight(3))); });
    auto others = tapes.doorStates({1, 2, 4, 5, 6});
    test.startTaping();
    game.tick();
    bool risen = false;
    for (int frame = 0; frame < 300 && !(risen && door(3).state == DOOR_CLOSED); ++frame) {
        game.tick(); // Platform 3's timer fires every 30 frames, and every other firing finds it still moving.
        risen = risen || door(3).state == DOOR_OPEN;
    }
    test.stopTaping();
    EXPECT_EQ(platform, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN, DOOR_CLOSING, DOOR_CLOSED));
    EXPECT_EQ(height.max() - height.min(), 256);
    EXPECT_EQ(height.front(), height.min());
    EXPECT_EQ(height.back(), height.min());
    for (size_t i = 0; i < 5; ++i)
        EXPECT_TRUE(others.slice(i).contains(DOOR_OPENING)) << i;
}

GAME_TEST(MM8MovingWorld, TemplePlateSpraysPoisonEachTimeThePartyStepsOnIt) {
    // A plate in the Abandoned Temple sprays poison at the party each time the party steps onto it.
    ASSERT_NO_FATAL_FAILURE(beginMovingWorld(game));
    travel(game, 501); // The temple entrance on the island.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    pParty->pCharacters[0].health = 1000; // Survival fixture for eight sprays from a level 10 caster.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(12600, 2944, -639), 0); // On the floor west of a plate, facing it.
    auto onPlate = tapes.custom([] { return onEventPlate(kSprayEvent); });
    auto spraying = tapes.custom([] { return sprayInFlight(); });
    auto sprites = tapes.sprites();
    auto hp = tapes.totalHp();
    test.startTaping();
    game.tick();
    for (int step = 0; step < 2; ++step) {
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_FORWARD, [] { return onEventPlate(kSprayEvent); }));
        for (int frame = 0; frame < 100 && sprayInFlight(); ++frame)
            game.tick(); // The sprays fly at the party.
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_BACKWARDS, [] { return !onEventPlate(kSprayEvent); }));
    }
    test.stopTaping();
    EXPECT_EQ(onPlate, tape(false, true, false, true, false));
    EXPECT_EQ(spraying, tape(false, true, false, true, false));
    EXPECT_CONTAINS(sprites.flatten(), SPRITE_SPELL_WATER_POISON_SPRAY_IMPACT);
    EXPECT_LT(hp.delta(), 0);
}

GAME_TEST(MM8MovingWorld, TemplePlateFiresUnderThePartyButNotUnderAMonster) {
    // A monster over one of the Abandoned Temple's trap plates set it off every frame, and the volleys killed the party.
    ASSERT_NO_FATAL_FAILURE(beginMovingWorld(game));
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    travel(game, 501); // The temple entrance on the island.
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    engine->config->debug.NoActors.setValue(false); // The temple loaded without monsters, the one below is spawned.
    pParty->pCharacters[0].health = 1000; // Survival fixture for sprays from a level 10 caster.
    int couatl = -1;
    auto sprays = tapes.custom([] { return sprayCount(); });
    auto onPlate = tapes.custom([] { return onEventPlate(kSprayEvent); });
    auto couatlOverPlate = tapes.custom([&] { return couatl >= 0 && overEventPlate(pActors[couatl], kSprayEvent); });
    auto hp = tapes.totalHp();
    test.startTaping();
    game.teleportTo(temple, Vec3f(12800, 2650, -639), 90); // On the floor south of a plate, facing it.
    ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_FORWARD, [] { return onEventPlate(kSprayEvent); }));
    for (int frame = 0; frame < 100 && sprayInFlight(); ++frame)
        game.tick(); // The sprays fly at the party.
    game.teleportTo(temple, Vec3f(12800, 2450, -639), 90); // Back on the floor, further from the plate.
    couatl = game.spawnMonster(Vec3f(12800, 2944, -600), kYoungCouatl)->id;
    game.tick();
    test.stopTaping();
    EXPECT_EQ(sprays, tape(0, 4, 3, 1, 0));
    EXPECT_EQ(onPlate, tape(false, true, false));
    EXPECT_EQ(couatlOverPlate, tape(false, true));
    EXPECT_LT(hp.delta(), 0);
}

GAME_TEST(MM8MovingWorld, TemplePlateFiresUnderAWalkingPartyButNotUnderALevitatingOne) {
    // A levitating party set off the Abandoned Temple's trap plates, which MM8 lets it float over.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    engine->config->debug.NoActors.setValue(true);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    travel(game, 501); // The temple entrance on the island.
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    auto frames = tapes.custom([] { return std::tuple(mm8::partyLevitates(), onEventPlate(kSprayEvent), sprayInFlight()); });
    test.startTaping();
    for (bool levitate : {false, true}) {
        if (levitate)
            game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
        game.teleportTo(temple, Vec3f(12800, 2650, -639), 90); // On the floor south of a plate, facing it.
        ASSERT_NO_FATAL_FAILURE(walkUntil(game, INPUT_ACTION_MOVE_FORWARD, [] { return onEventPlate(kSprayEvent); }));
        for (int frame = 0; frame < 100 && sprayInFlight(); ++frame)
            game.tick(); // The sprays fly at the party.
    }
    test.stopTaping();
    for (bool levitate : {false, true}) {
        const auto walk = frames.filter([levitate](const auto &frame) { return std::get<0>(frame) == levitate; });
        EXPECT_TRUE(walk.contains([](const auto &frame) { return std::get<1>(frame); })) << levitate;
        EXPECT_EQ(walk.contains([](const auto &frame) { return std::get<2>(frame); }), !levitate) << levitate;
    }
}

GAME_TEST(MM8MovingWorld, TempleLightPuzzleStopsItsFourWallsWhereTheyAre) {
    // Starting the Abandoned Temple's light puzzle sets four walls moving. Once all eight lights burn, the temple's timer
    // stops the walls short of the end of their travel and they stay there.
    ASSERT_NO_FATAL_FAILURE(beginMovingWorld(game));
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    travel(game, 501); // The temple entrance on the island.
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    auto walls = tapes.doorStates({110, 111, 112, 113});
    auto stopped = tapes.custom([] {
        return std::ranges::all_of(kTempleWalls, [](int wall) { return static_cast<bool>(door(wall).attributes & DOOR_PAUSED); });
    });
    test.startTaping();
    game.tick();
    clickEvent(game, 63); // Starts the puzzle.
    for (int light = 102; light <= 109; ++light)
        clickEvent(game, light);
    for (int frame = 0; frame < 300 && mapVariable(temple, 10) != 15; ++frame)
        game.tick(); // The temple's timer finds all eight lights burning.
    test.stopTaping();
    auto travelled = tapes.custom([] {
        AccessibleVector<int> result;
        for (int wall : kTempleWalls)
            result.push_back(doorTravel(wall));
        return result;
    });
    test.startTaping();
    game.tick(10); // A moving wall would cover a unit a frame.
    test.stopTaping();
    EXPECT_EQ(walls, tape({DOOR_CLOSED, DOOR_CLOSED, DOOR_CLOSED, DOOR_CLOSED}, {DOOR_OPENING, DOOR_OPENING, DOOR_OPENING, DOOR_OPENING}));
    EXPECT_EQ(stopped, tape(false, true));
    ASSERT_EQ(travelled.size(), 1);
    for (int distance : travelled.front()) {
        EXPECT_GT(distance, 0);
        EXPECT_LT(distance, door(110).moveLength);
    }
}
