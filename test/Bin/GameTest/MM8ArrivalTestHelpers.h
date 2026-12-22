#pragma once

#include "Testing/Extensions/ThrowingAssertions.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"

struct ArrivalFloor {
    float z = 0;
    int face = -1; // -1 for outdoor terrain.
    int sector = 0; // 0 outdoors.
};

inline ArrivalFloor arrivalFloor() {
    // The floor the party's own update stands it on.
    ArrivalFloor result;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        result.z = GetIndoorFloorZ(pParty->pos + Vec3f(0, 0, pParty->radius), &result.sector, &result.face);
    } else {
        bool water = false;
        result.z = ODM_GetFloorLevel(pParty->pos, &water, &result.face);
    }
    return result;
}

inline void landOnArrivalFloor(EngineController &game) {
    // An arrival above the floor falls onto it. Outdoors the party isn't airborne within 32 units of the ground.
    for (int frame = 0; frame < 30 && (pParty->isAirborne() || std::abs(pParty->pos.z - arrivalFloor().z) > 1); ++frame)
        game.tick();
}

inline void settleOnArrivalFloor(EngineController &game) {
    // Ticks until the party stands still. The world update that moves the party skips the first frame after a map
    // change and waits out a paused clock. Then an arrival above the floor falls onto it, and an arrival on a ramp
    // steep enough to hold the party's collision sphere over a unit off the floor slides to the ramp's foot.
    for (int frame = 0; frame < 30 && ((engineFlags & ENGINE_SKIP_NEXT_WORLD_UPDATE) || gameTimer->isPaused()); ++frame)
        game.tick();
    for (int frame = 0; frame < 600; ++frame) {
        const Vec3f before = pParty->pos;
        const bool updates = !gameTimer->isPaused() && !(engineFlags & ENGINE_SKIP_NEXT_WORLD_UPDATE);
        game.tick();
        if (updates && !pParty->isAirborne() && (pParty->pos - before).length() < 0.01f)
            return;
    }
}

inline void expectStandingOnFloor() {
    // The party stands on a floor of a sector, or on the ground outdoors, and a fall from here starts at its feet.
    const ArrivalFloor floor = arrivalFloor();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        EXPECT_NE(floor.sector, 0);
        EXPECT_NE(floor.face, -1);
    }
    EXPECT_FALSE(pParty->isAirborne());
    EXPECT_NEAR(pParty->pos.z, floor.z, 1);
    EXPECT_NEAR(pParty->uFallStartZ, pParty->pos.z, 1);
}

inline void expectNotBelowFloor() {
    // The party is inside a sector and no lower than a unit under the floor there.
    const ArrivalFloor floor = arrivalFloor();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        EXPECT_NE(floor.sector, 0);
        EXPECT_NE(floor.face, -1);
    }
    EXPECT_GE(pParty->pos.z, floor.z - 1);
}

inline void expectOnFloor(int sector, int face, float height) {
    // The party stands on this floor face, and a fall from here starts at its feet.
    const ArrivalFloor floor = arrivalFloor();
    EXPECT_EQ(floor.sector, sector);
    EXPECT_EQ(floor.face, face);
    EXPECT_NEAR(floor.z, height, 0.01f); // Sloped floors carry a fraction.
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        EXPECT_EQ(pParty->floor_face_id, face);
    EXPECT_FALSE(pParty->isAirborne());
    EXPECT_NEAR(pParty->pos.z, floor.z, 1);
    EXPECT_NEAR(pParty->uFallStartZ, pParty->pos.z, 1);
}
