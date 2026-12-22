#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8WaterCasterTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static constexpr Pointi setBeaconTab = {493, 49};
static constexpr Pointi recallBeaconTab = {493, 101};
static constexpr Pointi middleBeaconSlot = {266, 239};

struct FailedTrip {
    std::string_view name;
    std::function<MapId(EngineController &)> reach; // Stops at the input that starts the trip, returns its destination.
    std::function<void(EngineController &)> start;
    int goldValues = 1;
    int dayValues = 1;
    int manaValues = 1; // Zero leaves the count unchecked.
};

static void standFacing(EngineController &game, int event) {
    // Stands the party in front of the face that runs the event, facing it.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            if (indoor && !pIndoor->GetSector(stand))
                continue;
            const int yaw = std::lround(std::atan2(-side * normal.y, -side * normal.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            return;
        }
    }
    throw Exception("No face runs event {} on {}", event, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static const mm8::TownPortalTown &ravenshoreTown() {
    const auto &towns = mm8::travelRules().townPortal;
    const auto town = std::ranges::find(towns, std::to_underlying(pMapTable->GetMapInfo("out02.odm")), &mm8::TownPortalTown::map);
    if (town == towns.end())
        throw Exception("Town Portal offers no town in Ravenshore");
    return *town;
}

static MapId reachDungeonDoor(EngineController &game) {
    // The island's temple door offers its entry dialog.
    standFacing(game, 501);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    return pMapTable->GetMapInfo("d05.blv");
}

static MapId reachArenaExit(EngineController &game) {
    // The Arena's exit leads straight out, with no dialog.
    const MapId arena = pMapTable->GetMapInfo("d42.blv");
    const auto &routes = mm8::travelRules().routes;
    const auto ride = std::ranges::find(routes, std::to_underlying(arena), &mm8::TransportRoute::map);
    ASSERT_NE(ride, routes.end());
    game.teleportTo(arena, ride->pos.toFloat(), 0);
    game.goToGame();
    const auto &exit = engine->_localEventMap.function(501);
    const auto move = std::ranges::find(exit, EVENT_MoveToMap, &EvtInstruction::opcode);
    ASSERT_NE(move, exit.end());
    ASSERT_EQ(move->data.move_map_descr.house_id, HOUSE_INVALID);
    ASSERT_EQ(move->data.move_map_descr.exit_pic_id, 0);
    standFacing(game, 501);
    return pMapTable->GetMapInfo(move->str);
}

static MapId reachTransport(EngineController &game, std::string_view map, bool boat, int *choice) {
    // A boat or stable on the map offers a scheduled ride to another map, and the party carries the fare.
    const auto &rules = mm8::travelRules();
    for (const auto &route : rules.routes)
        if (route.questBit)
            pParty->_questBits.set(static_cast<QuestBit>(route.questBit)); // Route permissions, before the map's reload script runs.
    if (map == "out02.odm")
        pParty->_questBits.reset(static_cast<QuestBit>(57)); // The native mainland ship door refuses entry while this flag is set.
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    HouseId house = HOUSE_INVALID;
    int routeId = mm8::kNoTransportRoute;
    for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId candidate = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        const int index = std::to_underlying(candidate) - mm8::kFirstTransportHouse;
        if (index < 0 || index >= mm8::kTransportHouseCount || (std::to_underlying(candidate) >= mm8::kFirstBoatHouse) != boat)
            continue;
        for (int option = 0; option < mm8::kTransportChoiceCount && routeId == mm8::kNoTransportRoute; ++option) {
            const int id = rules.houseRoutes[index][option];
            if (id != mm8::kNoTransportRoute && static_cast<MapId>(rules.routes[id].map) != engine->_currentLoadedMapId &&
                std::ranges::find(rules.routes[id].days, true) != rules.routes[id].days.end()) {
                house = candidate;
                routeId = id;
                *choice = option;
            }
        }
        if (routeId != mm8::kNoTransportRoute)
            break;
    }
    ASSERT_NE(routeId, mm8::kNoTransportRoute);
    const auto &route = rules.routes[routeId];
    const int day = std::ranges::find(route.days, true) - route.days.begin();
    pParty->playing_time += Duration::fromDays((day - pParty->uCurrentDayOfMonth % 7 + 7) % 7); // The ride leaves today.
    restAndHeal(0_ticks);
    pack_test::enterOutdoorHouse(game, map, house);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    pParty->SetGold(200);
    return static_cast<MapId>(route.map);
}

static MapId reachTownPortal(EngineController &game) {
    // The party drank from Ravenshore's fountain, so the book offers its town.
    pParty->_questBits.set(static_cast<QuestBit>(ravenshoreTown().questBit));
    return static_cast<MapId>(ravenshoreTown().map);
}

static void castTownPortal(EngineController &game) {
    const Pointi click = ravenshoreTown().iconPos + Pointi(10, 10); // Inside the smallest town icon.
    game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
    game.moveMouse(click);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, click);
}

static MapId reachLloydsBeacon(EngineController &game) {
    // A beacon is set on the island, and the party is in Ravenshore.
    Character &caster = pParty->pCharacters[0];
    caster.setSpellKnown(SPELL_WATER_LLOYDS_BEACON, true);
    const MapId island = engine->_currentLoadedMapId;
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, setBeaconTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, middleBeaconSlot);
    game.tick();
    game.tick(); // The book closes on the frame after the beacon is set.
    ASSERT_TRUE(caster.vBeacons[2].has_value());
    for (int frame = 0; frame < 600 && caster.timeToRecovery > 0_ticks; ++frame)
        game.tick(); // The caster recovers from setting the beacon.
    game.teleportTo(static_cast<MapId>(ravenshoreTown().map), ravenshoreTown().pos.toFloat(), 0);
    game.goToGame();
    return island;
}

static void recallLloydsBeacon(EngineController &game) {
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, recallBeaconTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, middleBeaconSlot);
}

static bool drewMainMenuRefusal(const TestMultiTape<DrawnText> &texts) {
    return std::ranges::any_of(texts.flatten(), [](const DrawnText &text) {
        return text.text.starts_with("The destination could not be loaded.");
    });
}

GAME_TEST(MM8TravelFailure, EveryStagedDepartureSurvivesAFailedDestination) {
    // A door, a scripted exit, a ride or a travel spell whose destination fails to load leaves the party where it set out.
    int choice = 0;
    const auto pressChoice = [&choice](EngineController &game) {
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", choice));
    };
    const std::array<FailedTrip, 6> trips = {{
        {"dungeon door", reachDungeonDoor, [](EngineController &game) { game.pressGuiButton("Transition_Yes"); }},
        {"scripted exit", reachArenaExit, [](EngineController &game) { game.pressAndReleaseKey(PlatformKey::KEY_SPACE); }},
        {"boat", [&choice](EngineController &game) { return reachTransport(game, "out01.odm", true, &choice); }, pressChoice, 3, 3, 0},
        {"stable", [&choice](EngineController &game) { return reachTransport(game, "out02.odm", false, &choice); }, pressChoice, 3, 3, 0},
        {"Town Portal", reachTownPortal, castTownPortal, 1, 1, 3},
        {"Lloyd's Beacon", reachLloydsBeacon, recallLloydsBeacon, 1, 1, 3},
    }};
    for (const FailedTrip &trip : trips) {
        SCOPED_TRACE(trip.name);
        test.prepareForNextTest();
        createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
        engine->config->debug.NoDamage.setValue(true); // Monsters at the doors and arrivals can't hurt the party.
        const MapId away = trip.reach(game);
        const MapId home = engine->_currentLoadedMapId;
        ASSERT_NE(away, home);

        auto mapTape = tapes.map();
        auto posTape = tapes.custom([] { return pParty->pos.xy(); }); // The reloaded map settles the party onto its ground.
        auto goldTape = tapes.gold();
        auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
        auto manaTape = charTapes.mp(0);
        auto statusTape = tapes.statusBar();
        auto screenTape = tapes.screen();
        test.startTaping();
        game.tick(); // Record the departure before the input changes it.
        mm8::testing::setDestinationLoadFailureForTest(away);
        MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
        trip.start(game);
        game.skipLoadingScreen(); // A ride first waits out its departure. The destination's loading screen runs into the departure's.
        test.stopTaping();

        EXPECT_EQ(mapTape, tape(home, away, home));
        EXPECT_EQ(posTape, tape(posTape.front()));
        EXPECT_EQ(goldTape.size(), trip.goldValues); // A fare is paid in the departure frame and comes back with the departure.
        EXPECT_EQ(goldTape.front(), goldTape.back());
        EXPECT_EQ(dayTape.size(), trip.dayValues);
        EXPECT_EQ(dayTape.front(), dayTape.back());
        if (trip.manaValues)
            EXPECT_EQ(manaTape.size(), trip.manaValues); // A ride's rest refills mana in between.
        EXPECT_EQ(manaTape.front(), manaTape.back());
        EXPECT_CONTAINS(statusTape, std::string("The destination could not be loaded."));
        EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    }
}

GAME_TEST(MM8TravelFailure, FailedReturnToTheDepartureGoesToTheMainMenu) {
    // The game quit when the departure a failed trip returned to failed to load as well.
    createClassProfileHero(game);
    const MapId away = reachDungeonDoor(game);
    const MapId home = engine->_currentLoadedMapId;
    auto mapTape = tapes.map();
    auto menuTape = tapes.custom([] { return GetCurrentMenuID(); });
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    game.tick(); // Record the departure before the input changes it.
    mm8::testing::setDestinationLoadFailureForTest(away);
    mm8::testing::setDestinationLoadFailureForTest(home);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressGuiButton("Transition_Yes");
    for (int frame = 0; frame < 100 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick(); // Both loading screens run, then the game leaves for the Main Menu.
    game.tick(); // The Main Menu draws its message.

    EXPECT_EQ(mapTape, tape(home, away, home));
    EXPECT_EQ(menuTape, tape(MENU_NONE, MENU_MAIN));
    EXPECT_TRUE(drewMainMenuRefusal(textTape));
}

GAME_TEST(MM8TravelFailure, FailedRespawnMapGoesToTheMainMenu) {
    // The game quit when the map a defeated party respawns on failed to load.
    createDeathHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    enterDeathDungeon(game);
    const MapId dungeon = engine->_currentLoadedMapId;
    const MapId island = pMapTable->GetMapInfo("out01.odm"); // A party that never reached Ravenshore respawns on the island.
    auto mapTape = tapes.map();
    auto deathTape = tapes.deaths();
    auto menuTape = tapes.custom([] { return GetCurrentMenuID(); });
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    game.tick(); // Record the dungeon before the fight.
    mm8::testing::setDestinationLoadFailureForTest(island);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    spawnDeathKillers(game);
    for (int frame = 0; frame < 1800 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick(); // The killers strike until the party falls, then the island fails to load.
    game.tick(); // The Main Menu draws its message.

    EXPECT_EQ(mapTape, tape(dungeon, island));
    EXPECT_EQ(deathTape, tape(0, 1));
    EXPECT_EQ(menuTape, tape(MENU_NONE, MENU_MAIN));
    EXPECT_TRUE(drewMainMenuRefusal(textTape));
}
