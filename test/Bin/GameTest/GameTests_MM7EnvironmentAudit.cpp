#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtContext.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Collisions.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "Io/KeyboardActionMapping.h"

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
    for (size_t faceId = 0; faceId < pIndoor->faces.size(); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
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
        return CeilingFixture{position, static_cast<int>(faceId), floorFace, sector};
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

GAME_TEST(MM7EnvironmentAudit, WalkingIntoGloamingWallPlateStartsItsAuthoredTransition) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_GLOAMING, Vec3f(), 0);
    auto face = std::ranges::find_if(pIndoor->faces, [](const BLVFace &candidate) {
        return candidate.eventId == 501 && candidate.Pressure_Plate() && !candidate.Ethereal() && candidate.polygonType == POLYGON_VerticalWall;
    });
    ASSERT_NE(face, pIndoor->faces.end());
    auto [position, yaw] = approachCampaignChainFace(*face);
    const int sector = pIndoor->GetSector(position);
    ASSERT_NE(sector, 0);
    position.z = BLV_GetFloorLevel(position, sector) + 1;
    game.teleportTo(MAP_CASTLE_GLOAMING, position, yaw);
    game.pressKey(PlatformKey::KEY_UP);
    for (int i = 0; i < 100 && current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == MAP_CASTLE_GLOAMING; ++i)
        game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d26.blv"));
}

GAME_TEST(MM7EnvironmentAudit, SteppingOntoCastleLambentRampPlateResetsItsCounter) {
    // Castle Lambent's reset plate could be crossed without resetting the tile puzzle.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    engine->config->settings.AlwaysRun.setValue(false);
    game.teleportTo(MAP_CASTLE_LAMBENT, Vec3f(64, -640, 1), 90); // The shipped entrance.
    game.goToGame();
    game.teleportTo(MAP_CASTLE_LAMBENT, Vec3f(0, 4570, 353), 270); // The flat floor inside the ring of ramp plates.
    engine->_persistentVariables.mapVars[4] = 1; // One step completed in the tile puzzle.

    auto counter = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[4]); });
    auto floor = tapes.custom([] { return pParty->floor_face_id; });
    auto hp = charTapes.hps();
    test.startTaping();
    game.tick();
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    game.pressKey(forward);
    for (int frame = 0; frame < 12 && pParty->pos.y > 4340; ++frame)
        game.tick();
    game.releaseKey(forward);
    game.tick();
    test.stopTaping();

    EXPECT_EQ(floor, tape(545, 546));
    EXPECT_EQ(counter, tape(1, 0));
    EXPECT_EQ(hp.size(), 1u);
}

GAME_TEST(MM7EnvironmentAudit, CollisionReportsCeilingButLeavesFloorToStepOnLogic) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(), 0);
    game.tick(); // Loading can return before the first nonzero movement delta.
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
    pParty->velocity = Vec3f(0, 0, 512); // A bounded upward contact within one settled frame.
    int floorFace = fixture->floor;
    int event = 0;
    ProcessPartyCollisionsBLV(fixture->sector, 0, &floorFace, &event);
    EXPECT_EQ(event, 60000);
    pParty->pos = fixture->partyPosition;
    pParty->pos.z = floor.boundingBox.z1 + 10;
    pParty->floor_face_id = -1;
    pParty->velocity = Vec3f(0, 0, -512);
    event = 0;
    ProcessPartyCollisionsBLV(fixture->sector, 0, &floorFace, &event);
    EXPECT_EQ(event, 0); // Floor contact must not reintroduce the lift retrigger fixed by #2244.
    ceiling.attributes = ceilingAttributes;
    ceiling.eventId = ceilingEvent;
    floor.attributes = floorAttributes;
    floor.eventId = floorEvent;
    pParty->velocity = Vec3f();
}

GAME_TEST(MM7EnvironmentAudit, WromthraxsCaveDoorStandsThePartyOnTheCaveFloor) {
    // The Tatalia door into Wromthrax's Cave put the party under the cave floor, the only floor where it arrives.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_TATALIA, Vec3f(-1024, 21338, 2707), 90); // In the mouth of the cave, facing its door.
    auto mapTape = tapes.map();
    auto xyTape = tapes.custom([] { return pParty->pos.xy(); });
    auto zTape = tapes.custom([] { return static_cast<int>(pParty->pos.z); });
    auto fallStartTape = tapes.custom([] { return pParty->uFallStartZ; });
    auto airborneTape = tapes.custom([] { return pParty->isAirborne(); });
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    test.startTaping();
    game.tick();

    EXPECT_EQ(mapTape, tape(MAP_WROMTHRAXS_CAVE));
    EXPECT_EQ(xyTape, tape(Vec2f(-2568, -143)));
    EXPECT_EQ(zTape, tape(192));
    EXPECT_EQ(fallStartTape, tape(192));
    EXPECT_EQ(airborneTape, tape(false));
}

GAME_TEST(MM7EnvironmentAudit, TunnelsToEeofolEvent451LandsThePartyOnAFloor) {
    // Tunnels to Eeofol event 451 sent the party to a point over no floor, where the indoor update asserts. No face
    // or decoration of the map runs the event, so it runs by hand.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_TUNNELS_TO_EEOFOL, Vec3f(-192, -960, 0), 0); // The map's Party Start.
    auto xyTape = tapes.custom([] { return pParty->pos.xy(); });
    auto sectorTape = tapes.custom([] { return pBLVRenderParams->uPartySectorID; });
    test.startTaping();
    game.tick();

    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 451)); });
    game.tick();

    EXPECT_EQ(xyTape, tape(Vec2f(-192, -960), Vec2f(-1664, 6336)));
    EXPECT_EQ(sectorTape, tape(38, 4));
}

GAME_TEST(MM7EnvironmentAudit, PartyOnASteepHarmondaleSlopeSlidesDownToTheFlatGround) {
    // A party on a steep hillside slid one step down it and stuck there. It slides down to the flat ground at its foot.
    constexpr float slopeFoot = 15872; // The steep tile's west edge, where flat ground at height 64 begins.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_HARMONDALE, Vec3f(16300, -3328, 546), 0); // Most of the way up a steep slope east of the flat.
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto z = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();
    game.tick();
    const auto resting = [&] { return pParty->pos.x < slopeFoot && pParty->pos.z == 65; };
    for (int frame = 0; frame < 100 && !resting(); ++frame)
        game.tick();
    EXPECT_GT(x.front(), slopeFoot);
    EXPECT_LT(x.back(), slopeFoot);
    EXPECT_TRUE(x.adjacentDeltas().filter([](float delta) { return delta >= 0; }).empty());
    EXPECT_LE(z.max(), 546);
    EXPECT_EQ(z.back(), 65);
}

GAME_TEST(MM7EnvironmentAudit, WalkingDownALongBarrowRampDoesNotHurtTheParty) {
    // Walking down a long ramp hurt the party at its foot as if it had fallen from the top.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    engine->config->settings.AlwaysRun.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("mdk03.blv"), Vec3f(200, 1280, -55), 0); // The top of a long ramp, facing down it.
    auto z = tapes.custom([] { return pParty->pos.z; });
    auto hp = charTapes.hps();
    test.startTaping();
    game.tick();
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    game.pressKey(forward);
    for (int frame = 0; frame < 100 && pParty->floor_face_id != 168; ++frame) // The flat floor at the ramp's foot.
        game.tick();
    game.releaseKey(forward);
    game.tick(); // Fall damage lands on the frame after the party touches the floor.
    EXPECT_EQ(pParty->floor_face_id, 168);
    EXPECT_GT(z.front() - z.back(), 512); // Further down than a fall can drop the party unhurt.
    EXPECT_EQ(hp.size(), 1);
}
