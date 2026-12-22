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
    // Stands in front of the face, aims at it and returns whether a click would reach it.
    const BLVFace &face = pIndoor->faces[faceId];
    const Vec3f center = face.boundingBox.center();
    const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
    float floor = center.z;
    for (int vertex : face.vertexIds)
        floor = std::min(floor, pIndoor->vertices[vertex].z);
    for (int side : {1, -1}) {
        for (int distance : {100, 180, 250, 320}) {
            const Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance, floor + 1);
            if (!pIndoor->GetSector(stand))
                continue; // This side is inside a wall.
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            pParty->velocity = Vec3f();
            try {
                game.pointMouseAtFace(faceId);
            } catch (const Exception &) {
                continue; // Something stands between the party and the face.
            }
            if (engine->PickMouseForInteraction().pid == Pid::face(faceId))
                return true;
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
