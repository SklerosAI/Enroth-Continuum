#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/AccessibleVector.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"

namespace npc_script_test {

inline std::vector<std::pair<std::string, std::string>> eventFiles() {
    // Every script the game runs, as (map file, evt file), with global.evt under an empty map name.
    std::vector<std::pair<std::string, std::string>> result = {{"", "global.evt"}};
    std::set<std::string> seen;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.empty() && seen.insert(file).second)
            result.emplace_back(file, file.substr(0, file.rfind('.')) + ".evt");
    }
    return result;
}

inline EvtProgram loadEvents(const std::string &file) {
    return EvtProgram::load(engine->resources()->eventsData(file), GameTitle::MM8);
}

inline std::map<HouseId, std::pair<std::string, int>> houseDoors() {
    // The map and event of the first interactive door into each house.
    std::map<HouseId, std::pair<std::string, int>> result;
    for (const auto &[map, file] : eventFiles()) {
        if (map.empty())
            continue;
        EvtProgram program = loadEvents(file);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SpeakInHouse)) {
            const HouseId house = program.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            if (program.isInteractive(trigger.eventId))
                result.emplace(house, std::pair(map, trigger.eventId));
        }
    }
    return result;
}

inline void arriveOn(EngineController &game, const std::string &map) {
    // Puts the party where the first shipped script that leads to the map puts it, standing on the map's floor.
    for (const auto &[from, file] : eventFiles()) {
        EvtProgram program = loadEvents(file);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_MoveToMap)) {
            const EvtInstruction &move = program.instruction(trigger.eventId, trigger.eventStep);
            const auto &to = move.data.move_map_descr;
            if (!ascii::noCaseEquals(move.str, map) || !(to.x || to.y || to.z))
                continue;
            game.goToGame();
            game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(to.x, to.y, to.z), to.yaw);
            game.tick();
            ASSERT_EQ(pMapTable->pInfos[engine->_currentLoadedMapId].fileName, map);
            return;
        }
    }
    FAIL() << "No script leads to " << map;
}

inline void clickIndoorDoor(EngineController &game, int event) {
    // Stands on the floor in front of a wall face that runs the event, a few distances out on either side, and clicks
    // it from the first spot where it is in reach.
    ASSERT_NO_FATAL_FAILURE(quest_repairs_test::selectReadyHero(game));
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.eventId != event || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        Vec3f low = pIndoor->vertices[face.vertexIds[0]]; // Face bounds carry a margin, the vertices don't.
        Vec3f high = low;
        for (int vertex : face.vertexIds) {
            const Vec3f &point = pIndoor->vertices[vertex];
            low = Vec3f(std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z));
            high = Vec3f(std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z));
        }
        const Vec3f center = (low + high) / 2;
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (float distance : {180.0f, 120.0f, 300.0f}) {
            for (float side : {1.0f, -1.0f}) {
                const Vec2f spot = center.xy() + normal * side * distance;
                int sector = 0;
                const float floor = GetIndoorFloorZ(Vec3f(spot.x, spot.y, high.z), &sector);
                if (sector == 0 || floor < low.z - 128 || floor > high.z)
                    continue; // No floor in front of the door, or one on another level.
                const Vec3f stand(spot.x, spot.y, floor + 1);
                const Vec2f delta = center.xy() - spot;
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, distance) *
                    180 / std::numbers::pi), -40, 40);
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(i);
                } catch (const Exception &) {
                    continue;
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(i))
                    continue; // Seen but out of reach, or behind another face.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                if (current_screen_type != SCREEN_GAME)
                    return;
            }
        }
    }
    FAIL() << "No face that runs event " << event << " could be clicked";
}

inline void enterThroughItsDoor(EngineController &game, HouseId house, const std::pair<std::string, int> &door) {
    // Walks up to the house's door and uses it, outdoors with Space or a click and indoors with a click.
    const auto &[map, event] = door;
    if (map.ends_with(".odm")) {
        pack_test::enterOutdoorHouse(game, map, house, event);
    } else {
        ASSERT_NO_FATAL_FAILURE(arriveOn(game, map));
        ASSERT_NO_FATAL_FAILURE(clickIndoorDoor(game, event));
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

inline AccessibleVector<int> houseResidents() {
    AccessibleVector<int> result;
    for (const HouseNpcDesc &desc : houseNpcs)
        if (desc.type == HOUSE_NPC && desc.npc)
            result.push_back(static_cast<int>(desc.npc - pNPCStats->pNPCData.data()));
    return result;
}

} // namespace npc_script_test
