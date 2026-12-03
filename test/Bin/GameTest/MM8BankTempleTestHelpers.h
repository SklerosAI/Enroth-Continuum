#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "MM8ClassPackTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"

inline constexpr HouseId sanctum = static_cast<HouseId>(75);

inline std::map<HouseId, std::string> authoredVenues(HouseType type) {
    // The houses of this type that an outdoor map's EVT opens, each with its map.
    std::map<HouseId, std::string> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const HouseId house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            if (std::to_underlying(house) > std::to_underlying(HOUSE_LAST))
                continue; // Ravenshore's throne room ending is a house past 2DEvents.txt.
            if (houseTable[house].uType == type)
                result.emplace(house, file);
        }
    }
    return result;
}

inline void enterVenue(EngineController &game, std::string_view map, HouseId house) {
    // Presses Space at the venue's authored door and turns to its proprietor.
    pack_test::enterOutdoorHouse(game, map, house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

inline void transfer(EngineController &game, DialogueId option, std::string_view amount) {
    // Picks Deposit or Withdraw, types the amount and confirms it with Enter.
    pack_test::pressHouseDialogue(game, option);
    for (char digit : amount) {
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_0) + digit - '0'));
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(3);
}

inline void donate(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option1");
    game.tick(2);
}

inline void restAtDaggerWoundTavern(EngineController &game) {
    // Rents a room at the Dagger Wound tavern and sleeps until the next dawn.
    for (const auto &[house, map] : authoredVenues(HOUSE_TYPE_TAVERN)) {
        if (pMapTable->GetMapInfo(map) != pMapTable->GetMapInfo("out01.odm"))
            continue;
        enterVenue(game, map, house);
        const auto day = pParty->GetPlayingTime().toDays();
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Finish sleeping until the next dawn.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), day + 1);
        return;
    }
    throw Exception("No authored Dagger Wound tavern");
}
