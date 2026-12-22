#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "GUI/GUIMessageQueue.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/Exception.h"

inline std::vector<std::string> statusTexts(EvtSource source, int eventId) {
    // Texts of the event's StatusText steps, in step order.
    const EvtProgram &program = source == EVT_SOURCE_GLOBAL ? engine->_globalEventMap : engine->_localEventMap;
    std::vector<std::string> result;
    for (const EvtInstruction &instruction : program.function(eventId))
        if (instruction.opcode == EVENT_StatusText)
            result.push_back(source == EVT_SOURCE_GLOBAL ? pNPCTopics[instruction.data.text_id - 1].pText
                                                         : engine->_levelStrings.at(instruction.data.text_id));
    return result;
}

inline int decorationAt(Vec3f position) {
    for (size_t i = 0; i < pLevelDecorations.size(); i++)
        if (pLevelDecorations[i].vPosition == position)
            return i;
    throw Exception("No decoration at ({}, {}, {})", position.x, position.y, position.z);
}

inline int decorationOfType(DecorationId type) {
    const auto decoration = std::ranges::find(pLevelDecorations, type, &LevelDecoration::uDecorationDescID);
    if (decoration == pLevelDecorations.end())
        throw Exception("No decoration of type {}", std::to_underlying(type));
    return decoration - pLevelDecorations.begin();
}

inline int decorationEvent(int decoration) {
    return decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[decoration].eventVarId]);
}

inline void clickDecoration(EngineController &game, int decoration) {
    // Stands the party a few steps from the decoration on the first side it can be seen from, and clicks it once. The
    // party looks straight ahead first, then down at the decoration's middle, because a low decoration this close is
    // below the bottom of the view.
    const Vec3f position = pLevelDecorations[decoration].vPosition;
    const float middle = pDecorationTable->decoration(pLevelDecorations[decoration].uDecorationDescID)->uDecorationHeight / 2.0f;
    for (bool aimed : {false, true}) {
        for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
            const Vec3f stand(position.x + side.x * 250, position.y + side.y * 250, position.z);
            const int yaw = std::lround(std::atan2(-side.y, -side.x) * 180 / std::numbers::pi);
            const int pitch = aimed ? std::clamp<int>(std::lround(std::atan2(middle - pParty->eyeLevel, 250.0f) * 180 / std::numbers::pi), -40, 40) : 0;
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            try {
                game.pointMouseAtDecoration(decoration);
            } catch (const Exception &) {
                continue; // Something stands between the party and the decoration on this side.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2); // Observe settled interaction feedback before the caller reads its tapes.
            ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
            return;
        }
    }
    throw Exception("Decoration {} can't be clicked from any side", decoration);
}

inline void clickEventFace(EngineController &game, int eventId) {
    // Stands the party just outside the outdoor object whose faces run the event, points at a face of it within reach
    // and clicks it once.
    std::vector<int> faceIds;
    Vec3f low, high;
    for (int i = 0; i < std::ssize(pOutdoor->faces); i++) {
        const BLVFace &face = pOutdoor->faces[i];
        if (face.eventId != eventId || !face.Clickable())
            continue;
        const Vec3f faceLow(face.boundingBox.x1, face.boundingBox.y1, face.boundingBox.z1);
        const Vec3f faceHigh(face.boundingBox.x2, face.boundingBox.y2, face.boundingBox.z2);
        low = faceIds.empty() ? faceLow : Vec3f(std::min(low.x, faceLow.x), std::min(low.y, faceLow.y), std::min(low.z, faceLow.z));
        high = faceIds.empty() ? faceHigh : Vec3f(std::max(high.x, faceHigh.x), std::max(high.y, faceHigh.y), std::max(high.z, faceHigh.z));
        faceIds.push_back(i);
    }
    for (int faceId : faceIds) {
        const Vec3f target = pOutdoor->faces[faceId].boundingBox.center();
        for (int distance : {100, 180, 250, 320}) {
            for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
                Vec3f stand(target.x, target.y, low.z + 1);
                if (side.x != 0)
                    stand.x = (side.x < 0 ? low.x : high.x) + side.x * distance;
                else
                    stand.y = (side.y < 0 ? low.y : high.y) + side.y * distance;
                const Vec2f delta = target.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(target.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(faceId);
                } catch (const Exception &) {
                    continue; // The face is hidden from this side.
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
                    continue; // The face is visible but out of reach.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(2); // Observe settled interaction feedback before the caller reads its tapes.
                ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
                return;
            }
        }
    }
    throw Exception("No face of event {} can be clicked", eventId);
}
