#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "MM8FortuneTestHelpers.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "GUI/UI/UIDialogue.h"
#include "Utility/ScopedRollback.h"

namespace event_fix_test {
inline std::string record(int id, int step, EvtOpcode opcode, std::string payload = {}) {
    if (opcode == EVENT_Exit && payload.empty())
        payload.push_back('\0'); // Native Exit retains its reserved byte after the five-byte record header.
    std::string result;
    result.push_back(static_cast<char>(4 + payload.size()));
    result.push_back(static_cast<char>(id));
    result.push_back(static_cast<char>(id >> 8));
    result.push_back(static_cast<char>(step));
    result.push_back(static_cast<char>(std::to_underlying(opcode)));
    return result + payload;
}

inline std::string variable(int raw, int value, int target = -1) {
    std::string result;
    result.push_back(static_cast<char>(raw));
    result.push_back(static_cast<char>(raw >> 8));
    for (int byte = 0; byte < 4; ++byte)
        result.push_back(static_cast<char>(static_cast<uint32_t>(value) >> (byte * 8)));
    if (target >= 0)
        result.push_back(static_cast<char>(target));
    return result;
}

struct Host { int face; int event; };
inline void settleNativeEntrance(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    // Original d05 event1 schedules SpeakNPC452 during map load. Normal message processing opens it on a
    // later tick. A picker can still see native faces beneath the dialogue, but that is not viewport input.
    // Fresh loads may already have satisfied the native greeting gate, so only acknowledge an actual offer.
    if (bDialogueUI_InitializeActor_NPC_ID) {
        ASSERT_EQ(bDialogueUI_InitializeActor_NPC_ID, 452);
        for (int frame = 0; frame < 40 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    }
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        ASSERT_EQ(speakingNpcId, 452);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(bDialogueUI_InitializeActor_NPC_ID, 0);
}

inline bool movingFace(int faceId) {
    return std::ranges::any_of(pIndoor->doors, [&](const BLVDoor &door) {
        return door.numFaces && std::find(door.pFaceIDs, door.pFaceIDs + door.numFaces, faceId) != door.pFaceIDs + door.numFaces;
    });
}

inline Host findHost(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(settleNativeEntrance(game));
    // Real native face geometry and picker, with explicit placement. Only the script payload is a mod fixture.
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const auto &face = pIndoor->faces[i];
        if (!face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !face.eventId ||
            face.facePlane.normal.xy().length() < 0.5f || movingFace(i))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float bottom = center.z;
        for (int vertex : face.vertexIds)
            bottom = std::min(bottom, pIndoor->vertices[vertex].z);
        Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, bottom + 1);
        // A wall's lowest vertex is not necessarily the floor underneath the party. Use the same native
        // feet+radius query as party physics, and reject vertical portals, ceilings and moving supports.
        int sector = 0, floorFace = -1;
        const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
        if (!sector || floor <= -29000 || floorFace < 0 || movingFace(floorFace) ||
            pIndoor->faces[floorFace].polygonType != POLYGON_Floor)
            continue;
        stand.z = floor + 1;
        bool supported = true;
        const float radius = pParty->radius;
        for (Vec3f offset : {Vec3f(radius, 0, 0), Vec3f(-radius, 0, 0), Vec3f(0, radius, 0), Vec3f(0, -radius, 0)}) {
            int edgeSector = 0, edgeFace = -1;
            const float edgeFloor = GetIndoorFloorZ(stand + offset + Vec3f(0, 0, radius), &edgeSector, &edgeFace);
            if (!edgeSector || edgeFace < 0 || std::abs(edgeFloor - floor) > 1 || movingFace(edgeFace)) {
                supported = false;
                break;
            }
        }
        if (!supported)
            continue;
        pParty->velocity = {};
        game.teleportTo(engine->_currentLoadedMapId, stand, std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi));
        game.tick(16); // Let ordinary collision/gravity settle; do not pin the pose or suppress world updates.
        if ((pParty->pos - stand).length() > 2 || pParty->velocity.length() > 1 || pParty->isAirborne())
            continue;
        try {
            game.pointMouseAtFace(i);
            const Vec3f settled = pParty->pos;
            game.tick(16);
            game.pointMouseAtFace(i); // The eventual script/click path also advances real frames.
            if ((pParty->pos - settled).length() > 1 || pParty->velocity.length() > 1 || pParty->isAirborne())
                continue;
        } catch (const Exception &) {
            continue;
        }
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::face(i));
        return {static_cast<int>(i), face.eventId};
    }
    throw Exception("MM8 mod-script fixture has no stable supported native face input host");
}

inline void create(EngineController &game) {
    engine->config->debug.NoActors.setValue(false); // Complete original actor banks must load before declaring isolation.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    game.teleportTo(pMapTable->GetMapInfo("d05.blv"), Vec3f(0, 0, 0), 0); // Declared indoor/component placement.
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(pActors.empty());
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Removed; // Declared post-load isolation retains every original native actor record.
    });
    ASSERT_NO_FATAL_FAILURE(settleNativeEntrance(game));
}

inline void bindEventScript(EngineController &game, const std::string &script) {
    game.runGameRoutine([&] { engine->_localEventMap = EvtProgram::load(Blob::fromString(script), GameTitle::MM8); });
}

inline void click(EngineController &game, Host host) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(bDialogueUI_InitializeActor_NPC_ID, 0);
    game.pointMouseAtFace(host.face);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::face(host.face));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline std::string skillScript(int event, int raw, bool continuation = false) {
    std::string result = record(event, 0, EVENT_ForPartyMember, std::string(1, '\0'));
    if (!continuation) {
        result += record(event, 1, EVENT_Set, variable(raw, 3));
        result += record(event, 2, EVENT_Add, variable(raw, 4)); // Native OR and common addition agree at3|4=3+4=7.
        result += record(event, 3, EVENT_Subtract, variable(raw, 2));
        result += record(event, 4, EVENT_Compare, variable(raw, 5, 7));
        result += record(event, 5, EVENT_Set, variable(125, 0));
        result += record(event, 6, EVENT_Exit);
        result += record(event, 7, EVENT_Set, variable(125, 1));
        result += record(event, 8, EVENT_Exit);
    } else {
        result += record(event, 1, EVENT_Add, variable(raw, 2)); //5|2=5+2=7, then subtract1=>6.
        result += record(event, 2, EVENT_Subtract, variable(raw, 1));
        result += record(event, 3, EVENT_Compare, variable(raw, 6, 6));
        result += record(event, 4, EVENT_Set, variable(125, 0));
        result += record(event, 5, EVENT_Exit);
        result += record(event, 6, EVENT_Set, variable(125, 1));
        result += record(event, 7, EVENT_Exit);
    }
    return result;
}

inline void skillInputs(EngineController &game, Host host, bool continuation = false) {
    for (int raw = 0x61; raw <= 0x66; ++raw) {
        SCOPED_TRACE(raw);
        ASSERT_NO_FATAL_FAILURE(bindEventScript(game, skillScript(host.event, raw, continuation)));
        engine->_persistentVariables.mapVars[0] = 77; // Branch-result sentinel, not a skill output.
        ASSERT_NO_FATAL_FAILURE(click(game, host));
        const bool fixed = engine->config->gameplay.FixMM8EventSkills.value();
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], fixed ? 1 : 0);
    }
}

inline void expectSkills(const Party &party, int rank) {
    for (int native = 29; native <= 34; ++native)
        EXPECT_EQ(party.pCharacters[0].getSkillValue(*mm8::engineSkill(native)), rank ? CombinedSkillValue::novice(rank) : CombinedSkillValue::none());
}

inline int doorIndex(int excludedFace = -1) {
    for (size_t i = 0; i < pIndoor->doors.size(); ++i) {
        const auto &door = pIndoor->doors[i];
        if (excludedFace >= 0 && door.numFaces && std::find(door.pFaceIDs, door.pFaceIDs + door.numFaces, excludedFace) != door.pFaceIDs + door.numFaces)
            continue;
        if (door.doorId < 256 && door.numVertices && door.moveLength >= 64 && door.openSpeed && door.closeSpeed &&
            1000 * door.moveLength / door.openSpeed >= 1000 && 1000 * door.moveLength / door.closeSpeed >= 1000)
            return i;
    }
    throw Exception("MM8 mod-script fixture has no finite native moving door");
}

inline std::string doorScript(Host host, int door, DoorAction action) {
    std::string payload;
    payload.push_back(static_cast<char>(door));
    payload.push_back(static_cast<char>(std::to_underlying(action)));
    return record(host.event, 0, EVENT_ChangeDoorState, payload) + record(host.event, 1, EVENT_Exit);
}
} // namespace event_fix_test
