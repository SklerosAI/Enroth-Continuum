#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "MM8EnvironmentTestHelpers.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"

inline bool aimAtIndoorFace(EngineController &game, int faceId) {
    // Stands on the floor in front of the face, aims at it and returns whether a click would reach it.
    const BLVFace &face = pIndoor->faces[faceId];
    const Vec3f center = face.boundingBox.center();
    const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
    for (int side : {1, -1}) {
        for (int distance : {100, 180, 250, 320}) {
            const float x = center.x + side * normal.x * distance;
            const float y = center.y + side * normal.y * distance;
            int sector = 0;
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(Vec3f(x, y, center.z), &sector, &floorFace);
            if (floor <= -29000 || floorFace == -1 || floor > center.z)
                continue; // No floor below the face on this side, the spot is inside a wall or outside the map.
            const Vec3f stand(x, y, floor + 1);
            int standSector = 0;
            if (GetApproximateIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &standSector) <= -29000)
                continue; // The party's own floor check would find nothing to stand on.
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimed = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aimed, 0, -20, 20}) {
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(faceId);
                } catch (const Exception &) {
                    continue; // Something stands between the party and the face, or the face is out of view.
                }
                if (engine->PickMouseForInteraction().pid == Pid::face(faceId))
                    return true;
            }
        }
    }
    return false;
}

inline void clickEvent(EngineController &game, int eventId) {
    // Clicks a face that runs the event once, indoors or outdoors.
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        clickEventFace(game, eventId);
        return;
    }
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId != eventId || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!aimAtIndoorFace(game, faceId))
            continue;
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The event runs on the frame after the click.
        return;
    }
    throw Exception("No reachable face of event {}", eventId);
}

inline std::optional<int> mapVariable(MapId map, int index) {
    // The map's event variable, or nothing while another map is loaded.
    if (engine->_currentLoadedMapId != map)
        return std::nullopt;
    return engine->_persistentVariables.mapVars[index];
}
