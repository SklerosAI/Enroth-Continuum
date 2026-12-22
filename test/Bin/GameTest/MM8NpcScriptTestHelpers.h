#pragma once

#include <gtest/gtest.h>

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/AccessibleVector.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/UI/UIHouses.h"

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

inline void enterThroughItsDoor(EngineController &game, HouseId house, const std::pair<std::string, int> &door) {
    // Walks up to the house's door and uses it, outdoors with Space or a click and indoors with a click.
    const auto &[map, event] = door;
    if (map.ends_with(".odm")) {
        pack_test::enterOutdoorHouse(game, map, house, event);
    } else {
        ASSERT_NO_FATAL_FAILURE(arriveOn(game, map));
        ASSERT_NO_FATAL_FAILURE(quest_repairs_test::clickIndoorEvent(game, event));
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
