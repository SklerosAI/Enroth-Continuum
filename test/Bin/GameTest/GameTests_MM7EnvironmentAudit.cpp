#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Collisions.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "MM7CampaignChain.h"

namespace {
void finishRestWait(EngineController &game) {
    for (int i = 0; currentRestType != REST_NONE && i < 1000; ++i)
        game.tick();
    ASSERT_EQ(currentRestType, REST_NONE);
}

void waitOneHour(EngineController &game) {
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    finishRestWait(game);
}

struct CeilingFixture {
    Vec3f partyPosition;
    int ceiling;
    int floor;
    int sector;
};

std::optional<CeilingFixture> findCeilingFixture() {
    for (const BLVFace &face : pIndoor->faces) {
        if (face.polygonType != POLYGON_Ceiling || face.Ethereal())
            continue;
        Vec3f position = face.boundingBox.center();
        position.z = face.boundingBox.z1 - pParty->height - 10;
        if (!face.Contains(position, MODEL_INDOOR))
            continue;
        int sector = pIndoor->GetSector(position);
        if (!sector)
            continue;
        int floorFace = -1;
        const float floor = BLV_GetFloorLevel(position, sector, &floorFace);
        if (floorFace < 0 || pIndoor->faces[floorFace].polygonType != POLYGON_Floor || position.z <= floor + 64)
            continue;
        return CeilingFixture{position, face.faceId, floorFace, sector};
    }
    return std::nullopt;
}
} // namespace

GAME_TEST(MM7EnvironmentAudit, SunRisesAtFiveAfterRestingThroughNight) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    auto sunTape = tapes.custom([] {
        return std::tuple(pParty->uCurrentHour, pParty->uCurrentMinute, pOutdoor->vSunlight, pOutdoor->max_terrain_dimming_level);
    });
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int i = 0; pParty->uCurrentHour != 4 && i < 24; ++i)
        waitOneHour(game);
    ASSERT_EQ(pParty->uCurrentHour, 4);
    for (int i = 0; pParty->uCurrentMinute < 55 && i < 12; ++i) {
        game.pressAndReleaseButton(BUTTON_LEFT, {140, 320}); // Wait five minutes.
        game.tick();
        finishRestWait(game);
    }
    ASSERT_EQ(pParty->uCurrentMinute, 55);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    for (int i = 0; (pParty->uCurrentHour != 5 || pParty->uCurrentMinute != 1) && i < 20000; ++i)
        game.tick();
    ASSERT_EQ(pParty->uCurrentHour, 5);
    ASSERT_EQ(pParty->uCurrentMinute, 1);
    const auto atFive = sunTape.filter([](const auto &frame) {
        return std::get<0>(frame) == 5 && std::get<1>(frame) == 0;
    });
    ASSERT_FALSE(atFive.empty());
    for (const auto &[hour, minute, sun, dimming] : atFive) {
        EXPECT_EQ(sun, Vec3f(1, 0, 0));
        EXPECT_EQ(dimming, 20);
    }
    EXPECT_LT(pOutdoor->vSunlight.x, 1.0f);
    EXPECT_GT(pOutdoor->vSunlight.z, 0.0f);
}

GAME_TEST(MM7EnvironmentAudit, SunlightCacheTracksNightAndKeepsDaylightFormula) {
    game.startNewGame();
    for (int hour : {21, 0, 4, 5, 13, 20}) {
        SCOPED_TRACE(hour);
        pParty->uCurrentHour = hour;
        pParty->uCurrentMinute = 37;
        pOutdoor->uLastSunlightUpdateMinute = 12;
        pOutdoor->UpdateSunlightVectors();
        EXPECT_EQ(pOutdoor->uLastSunlightUpdateMinute, 37u);
        if (hour >= 5 && hour < 21) {
            const float minutes = 37 + 60 * (hour - 5);
            EXPECT_NEAR(pOutdoor->vSunlight.x, std::cos(minutes * 3.141592653589793 / 960), 0.00001f);
            EXPECT_NEAR(pOutdoor->vSunlight.z, std::sin(minutes * 3.141592653589793 / 960), 0.00001f);
        }
    }
}

GAME_TEST(MM7EnvironmentAudit, WalkingIntoLincolnWallPlateMovesDoors) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_LINCOLN, Vec3f(), 0);
    auto face = std::ranges::find_if(pIndoor->faces, [](const BLVFace &candidate) {
        return candidate.eventId == 155 && candidate.Pressure_Plate() && !candidate.Ethereal() && candidate.polygonType == POLYGON_VerticalWall;
    });
    ASSERT_NE(face, pIndoor->faces.end());
    const Vec3f planePoint = face->boundingBox.center();
    const Vec3f normal = face->facePlane.normal;
    auto [position, yaw] = approachCampaignChainFace(*face);
    const int sector = pIndoor->GetSector(position);
    ASSERT_NE(sector, 0);
    position.z = BLV_GetFloorLevel(position, sector) + 1;
    game.teleportTo(MAP_LINCOLN, position, yaw);
    engine->_persistentVariables.mapVars[2] = 1; // Authored prerequisite for this door plate.
    auto door = std::ranges::find(pIndoor->doors, 50u, &BLVDoor::doorId);
    ASSERT_NE(door, pIndoor->doors.end());
    ASSERT_EQ(door->state, DOOR_OPEN); // Native mesh initial state; the passage is physically shut.
    auto pastDoor = tapes.custom([=] { return dot(pParty->pos - planePoint, normal) < 0; });
    test.startTaping();
    fmt::print("wall fixture start: position=({},{},{}), intended={}, dt={}, paused={}, sector={}, height={}, radius={}\n",
               pParty->pos.x, pParty->pos.y, pParty->pos.z, face->faceId, gameTimer->dt().ticks(), gameTimer->isPaused(), pBLVRenderParams->uPartySectorID, pParty->height, pParty->radius);
    game.pressKey(PlatformKey::KEY_UP);
    for (int i = 0; i < 100; ++i) {
        game.tick();
        if (i == 0 || i == 9 || i == 99)
            fmt::print("wall fixture tick {}: position=({},{},{}), collision={}, delta={}, adjusted={}, screen={}, mapvar={}\n",
                       i, pParty->pos.x, pParty->pos.y, pParty->pos.z, collision_state.pid.packed(), collision_state.move_distance, collision_state.adjusted_move_distance,
                       std::to_underlying(current_screen_type), engine->_persistentVariables.mapVars[2]);
    }
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    EXPECT_NE(door->state, DOOR_OPEN);
    EXPECT_CONTAINS(pastDoor, true);
}

GAME_TEST(MM7EnvironmentAudit, CollisionReportsCeilingButLeavesFloorToStepOnLogic) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(), 0);
    const auto fixture = findCeilingFixture();
    ASSERT_TRUE(fixture.has_value());
    BLVFace &ceiling = pIndoor->faces[fixture->ceiling];
    BLVFace &floor = pIndoor->faces[fixture->floor];
    const FaceAttributes ceilingAttributes = ceiling.attributes;
    const FaceAttributes floorAttributes = floor.attributes;
    const uint16_t ceilingEvent = ceiling.eventId;
    const uint16_t floorEvent = floor.eventId;
    ceiling.attributes |= FACE_PRESSURE_PLATE;
    ceiling.eventId = 60000; // Synthetic in-memory collision sentinel; never dispatched or written to owned data.
    floor.attributes |= FACE_PRESSURE_PLATE;
    floor.eventId = 60001;
    pParty->pos = fixture->partyPosition;
    pParty->floor_face_id = -1;
    pParty->velocity = Vec3f(0, 0, 0.5f); // Collision velocities are units per millisecond.
    fmt::print("ceiling fixture start: position=({},{},{}), ceiling={}, floor={}, sector={}, dt={}, plane={}, normal=({},{},{})\n",
               pParty->pos.x, pParty->pos.y, pParty->pos.z, fixture->ceiling, fixture->floor, fixture->sector, gameTimer->dt().ticks(),
               ceiling.facePlane.signedDistanceTo(pParty->pos), ceiling.facePlane.normal.x, ceiling.facePlane.normal.y, ceiling.facePlane.normal.z);
    int floorFace = fixture->floor;
    int event = 0;
    ProcessPartyCollisionsBLV(fixture->sector, 0, &floorFace, &event);
    fmt::print("ceiling fixture result: position=({},{},{}), collision={}, delta={}, adjusted={}, floor={}, event={}\n",
               pParty->pos.x, pParty->pos.y, pParty->pos.z, collision_state.pid.packed(), collision_state.move_distance, collision_state.adjusted_move_distance, floorFace, event);
    EXPECT_EQ(event, 60000);
    pParty->pos = fixture->partyPosition;
    pParty->pos.z = floor.boundingBox.z1 + 10;
    pParty->floor_face_id = -1;
    pParty->velocity = Vec3f(0, 0, -0.5f);
    event = 0;
    ProcessPartyCollisionsBLV(fixture->sector, 0, &floorFace, &event);
    fmt::print("floor fixture result: position=({},{},{}), collision={}, delta={}, adjusted={}, floor={}, event={}\n",
               pParty->pos.x, pParty->pos.y, pParty->pos.z, collision_state.pid.packed(), collision_state.move_distance, collision_state.adjusted_move_distance, floorFace, event);
    EXPECT_EQ(event, 0); // Floor contact must not reintroduce the lift retrigger fixed by #2244.
    ceiling.attributes = ceilingAttributes;
    ceiling.eventId = ceilingEvent;
    floor.attributes = floorAttributes;
    floor.eventId = floorEvent;
    pParty->velocity = Vec3f();
}
