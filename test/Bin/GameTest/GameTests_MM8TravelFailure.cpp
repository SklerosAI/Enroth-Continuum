#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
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

static MapId reachDungeonExit(EngineController &game) {
    // The party walked into the island's temple, and the temple's way out offers the exit dialog.
    pParty->_questBits.set(static_cast<QuestBit>(403)); // The temple's recruit has joined, so arriving opens no offer.
    enterDeathDungeon(game);
    standFacing(game, 501);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    return pMapTable->GetMapInfo("out01.odm");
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

class ByteIdentities {
 public:
    int operator()(const std::optional<std::string> &bytes) {
        // Numbers byte strings in the order they are first seen, and a missing one as -1.
        if (!bytes)
            return -1;
        const auto found = std::ranges::find(_values, *bytes);
        if (found != _values.end())
            return static_cast<int>(found - _values.begin());
        _values.push_back(*bytes);
        return static_cast<int>(_values.size()) - 1;
    }

    const std::string &at(int id) const {
        return _values.at(id);
    }

 private:
    std::vector<std::string> _values;
};

static std::optional<std::string> saveBytes(std::string_view name) {
    const std::string path = fmt::format("saves/{}", name);
    return ufs->exists(path) ? std::optional<std::string>(ufs->read(path).str()) : std::nullopt;
}

static std::optional<std::string> parkedBytes(const std::string &name) {
    const auto found = pMapDeltas.find(name);
    return found == pMapDeltas.end() ? std::nullopt : std::optional<std::string>(found->second.str());
}

static bool mistformActive(const Character &character) {
    return character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active();
}

GAME_TEST(MM8TravelFailure, EveryStagedDepartureSurvivesAFailedDestination) {
    // A door, a scripted exit, a ride or a travel spell whose destination fails to load leaves the party where it set out.
    int choice = 0;
    const auto pressChoice = [&choice](EngineController &game) {
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", choice));
    };
    const auto confirmTransition = [](EngineController &game) { game.pressGuiButton("Transition_Yes"); };
    const std::array<FailedTrip, 7> trips = {{
        {"dungeon door", reachDungeonDoor, confirmTransition},
        {"dungeon exit", reachDungeonExit, confirmTransition},
        {"scripted exit", reachArenaExit, [](EngineController &game) { game.pressAndReleaseKey(PlatformKey::KEY_SPACE); }, 1, 3, 0},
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

GAME_TEST(MM8TravelFailure, FailedWalkHomeFromTheArenaKeepsTheWoundsBuffsFoodAndDays) {
    // The walk home from the Arena rests the party for five days and eats its food. When the destination fails to
    // load, the party stands in the Arena as wounded, buffed, recovering and fed as it was before the walk.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture, so only the walk changes the hero's health.
    const MapId away = reachArenaExit(game);
    const MapId arena = engine->_currentLoadedMapId;
    Character &hero = pParty->pCharacters[0];
    hero.health = 1; // Declared wound.
    hero.timeToRecovery = Duration::fromMinutes(30); // Declared recovery, far longer than the frames below.
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.pCharacterBuffs[CHARACTER_BUFF_BLESS],
        pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 7)); // Declared instead of cast. Only the walk's rest ends it.
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Apply(pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 8, 0, 0));
    pParty->SetFood(4); // One ration short of the walk, so it leaves the party weak.
    pParty->days_played_without_rest = 0;

    auto mapTape = tapes.map();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    auto foodTape = tapes.food();
    auto restlessTape = tapes.custom([] { return pParty->days_played_without_rest; });
    auto heroismTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active(); });
    auto hpTape = charTapes.hp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto weakTape = charTapes.custom(0, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
    auto blessTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active(); });
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    test.startTaping();
    game.tick(); // Record the departure before the input changes it.
    mm8::testing::setDestinationLoadFailureForTest(away);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.skipLoadingScreen(); // The destination's loading screen runs into the Arena's.
    test.stopTaping();

    EXPECT_EQ(mapTape, tape(arena, away, arena));
    EXPECT_EQ(dayTape, tape(dayTape.front(), dayTape.front() + 5, dayTape.front()));
    EXPECT_EQ(foodTape, tape(4, 0, 4));
    EXPECT_EQ(restlessTape, tape(0, 1, 0));
    EXPECT_EQ(hpTape, tape(1, pParty->pCharacters[0].GetMaxHealth(), 1)); // The rollback replaces the characters, so `hero` is stale.
    EXPECT_EQ(recoveringTape, tape(true, false, true));
    EXPECT_EQ(weakTape, tape(false, true, false));
    EXPECT_EQ(blessTape, tape(true, false, true));
    EXPECT_EQ(heroismTape, tape(true, false, true));
    EXPECT_CONTAINS(statusTape, std::string("The destination could not be loaded."));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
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

GAME_TEST(MM8TravelFailure, FailedReturnFromTheEndingGoesToTheMainMenu) {
    // The game quit when Ravenshore failed to load on the way back from the ending.
    createClassProfileHero(game);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    // Ravenshore's arrival script plays the ending for a party with the first bit and without the second, which the ending sets.
    pParty->_questBits.set(static_cast<QuestBit>(56));
    pParty->_questBits.reset(static_cast<QuestBit>(228));
    game.teleportTo(ravenshore, Vec3f(12894, -12153, 257), 270);
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    game.tick(51); // The certificate ignores input for its first five seconds.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW); // The farewell follows the rest of the ending's script.

    auto mapTape = tapes.map();
    auto menuTape = tapes.custom([] { return GetCurrentMenuID(); });
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    game.tick(); // Record the farewell before the input closes it.
    mm8::testing::setDestinationLoadFailureForTest(ravenshore);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    for (int frame = 0; frame < 100 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick(); // Ravenshore's loading screen runs, then the game leaves for the Main Menu.
    game.tick(); // The Main Menu draws its message.

    EXPECT_EQ(mapTape, tape(ravenshore));
    EXPECT_EQ(menuTape, tape(MENU_NONE, MENU_MAIN));
    EXPECT_TRUE(drewMainMenuRefusal(textTape));
}

GAME_TEST(MM8TravelRollbackProfile, DISABLED_WriteProfile) {
    // A save made in a dungeon after a failed exit loads in a new process. This process fails the exit and saves.
    ASSERT_TRUE(mm8::startupSessionProfile());
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Monsters in the temple can't hurt the party.
    const MapId island = reachDungeonExit(game);
    const MapId temple = engine->_currentLoadedMapId;
    auto mapTape = tapes.map();
    auto posTape = tapes.custom([] { return pParty->pos.xy(); }); // The reloaded temple settles the party onto its floor.
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    test.startTaping();
    game.tick(); // Record the departure before the input changes it.
    mm8::testing::setDestinationLoadFailureForTest(island);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressGuiButton("Transition_Yes");
    game.skipLoadingScreen(); // The island's loading screen runs into the temple's.
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(temple, island, temple));
    EXPECT_EQ(posTape, tape(posTape.front()));
    EXPECT_CONTAINS(statusTape, std::string("The destination could not be loaded."));
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    saveClassProfile(game, true);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto departure = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", resources);
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    ASSERT_TRUE(departure);
    ASSERT_TRUE(saved);
    EXPECT_EQ(departure->session->header().mapName(), "d05.blv");
    EXPECT_EQ(saved->session->header().mapName(), "d05.blv");
    EXPECT_EQ(saved->session->party().pos.xy(), departure->session->party().pos.xy());
    EXPECT_EQ(saved->session->party().GetGold(), departure->session->party().GetGold());
    const auto &before = departure->session->mapDeltas();
    const auto &after = saved->session->mapDeltas();
    ASSERT_TRUE(before.contains("out01.ddm"));
    ASSERT_EQ(after.size(), before.size());
    for (const auto &[name, bytes] : before) {
        if (name == "d05.dlv")
            continue;
        ASSERT_TRUE(after.contains(name));
        EXPECT_EQ(after.at(name).str(), bytes.str()) << name; // The island that failed to load left nothing in the save.
    }
}

GAME_TEST(MM8TravelRollbackProfile, DISABLED_VerifyProfile) {
    // The save made in a dungeon after a failed exit loads in a new process, and the same exit then reaches the island.
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    loadClassProfile(game, "save000.mm8");
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(saved);
    auto mapTape = tapes.map();
    auto posTape = tapes.custom([] { return pParty->pos.xy(); });
    test.startTaping();
    game.tick(); // Record the loaded party before the input changes it.
    standFacing(game, 501);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressGuiButton("Transition_Yes");
    game.skipLoadingScreen();
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(temple, island));
    EXPECT_EQ(posTape.front(), saved->session->party().pos.xy());
}

GAME_TEST(MM8DoorFailureProfile, DISABLED_WriteProfile) {
    // A door whose autosave or destination fails leaves the party and the autosave as the door found them, and the
    // autosave written before a failed destination loads in a new process. This process fails the island temple's
    // door three ways, then leaves the temple and saves.
    const auto profile = mm8::startupSessionProfile();
    ASSERT_TRUE(profile);
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Monsters at the doors can't hurt the party.
    pParty->_questBits.set(static_cast<QuestBit>(403)); // The temple's recruit has joined, so arriving opens no offer.
    pParty->pCharacters[0].health = 1; // Declared wound, which no door heals.
    ASSERT_TRUE(mm8::applyPersonalBuff(&pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM],
        pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 7)); // Declared instead of cast.
    const MapId island = engine->_currentLoadedMapId;
    const auto saves = *profile / "saves";
    const auto writable = std::filesystem::status(saves).permissions();
    constexpr auto writeBits = std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write;
    MM_AT_SCOPE_EXIT(std::error_code ignored; std::filesystem::permissions(saves, writable, ignored));
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    const auto files = std::make_shared<ByteIdentities>();
    const auto deltas = std::make_shared<ByteIdentities>();
    const auto autosaveTape = [&] { return tapes.custom([files] { return (*files)(saveBytes("autosave.mm8")); }); };
    const auto backupTape = [&] { return tapes.custom([files] { return (*files)(saveBytes("autosave.mm8.bak")); }); };
    const auto islandTape = [&] { return tapes.custom([deltas] { return (*deltas)(parkedBytes("out01.ddm")); }); };
    const auto templeTape = [&] { return tapes.custom([deltas] { return (*deltas)(parkedBytes("d05.dlv")); }); }; // A new game holds every map's shipped delta.
    const auto readAutosave = [] {
        return mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", engine->_mm8SessionResources->view());
    };

    // The autosave is written, then the temple fails to load.
    const MapId temple = reachDungeonDoor(game);
    int shippedTemple = -1;
    {
        auto mapTape = tapes.map();
        auto timeTape = tapes.time();
        auto posTape = tapes.custom([] { return pParty->pos.xy(); }); // The reloaded island settles the party onto its ground.
        auto hpTape = charTapes.hp(0);
        auto mistformTape = charTapes.custom(0, mistformActive);
        auto autosaves = autosaveTape();
        auto backups = backupTape();
        auto templeParked = templeTape();
        auto statusTape = tapes.statusBar();
        test.startTaping();
        game.tick(); // Record the departure. The open dialog keeps the clock stopped.
        mm8::testing::setDestinationLoadFailureForTest(temple);
        game.pressGuiButton("Transition_Yes");
        game.skipLoadingScreen(); // The temple's loading screen runs into the island's.
        test.stopTaping();
        EXPECT_EQ(mapTape, tape(island, temple, island));
        EXPECT_EQ(posTape, tape(posTape.front()));
        EXPECT_EQ(hpTape, tape(1));
        EXPECT_EQ(mistformTape, tape(true));
        ASSERT_EQ(autosaves.size(), 2);
        EXPECT_EQ(backups.back(), autosaves.front());
        ASSERT_EQ(templeParked.size(), 1);
        shippedTemple = templeParked.front();
        ASSERT_NE(shippedTemple, -1);
        EXPECT_CONTAINS(statusTape, std::string("The destination could not be loaded."));
        const auto departure = readAutosave();
        ASSERT_TRUE(departure);
        EXPECT_FALSE(departure->fromBackup);
        EXPECT_EQ(departure->session->header().mapName(), "out01.odm");
        EXPECT_EQ(departure->session->party().playing_time, timeTape.front());
        EXPECT_EQ(departure->session->party().pos.xy(), posTape.front());
        EXPECT_EQ(departure->session->party().pCharacters[0].health, 1);
        EXPECT_EQ(departure->session->party().pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].expireTime,
            pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].expireTime);
        ASSERT_TRUE(departure->session->mapDeltas().contains("d05.dlv"));
        EXPECT_TRUE(departure->session->mapDeltas().at("d05.dlv").str() == deltas->at(shippedTemple)); // The temple that failed to load left nothing in the save.
    }

    // The autosave is refused, then the temple fails to load.
    reachDungeonDoor(game);
    {
        auto mapTape = tapes.map();
        auto hpTape = charTapes.hp(0);
        auto mistformTape = charTapes.custom(0, mistformActive);
        auto autosaves = autosaveTape();
        auto backups = backupTape();
        auto templeParked = templeTape();
        auto statusTape = tapes.statusBar();
        test.startTaping();
        game.tick(); // Record the departure before the input changes it.
        std::filesystem::permissions(saves, writable & ~writeBits);
        mm8::testing::setDestinationLoadFailureForTest(temple);
        game.pressGuiButton("Transition_Yes");
        game.skipLoadingScreen();
        std::filesystem::permissions(saves, writable);
        test.stopTaping();
        EXPECT_EQ(mapTape, tape(island, temple, island));
        EXPECT_EQ(hpTape, tape(1));
        EXPECT_EQ(mistformTape, tape(true));
        EXPECT_EQ(autosaves.size(), 1);
        EXPECT_EQ(backups.size(), 1);
        EXPECT_EQ(templeParked, tape(shippedTemple));
        EXPECT_CONTAINS(statusTape, std::string("MM8 save could not be confirmed."));
        EXPECT_CONTAINS(statusTape, std::string("The destination could not be loaded."));
    }

    // The autosave is refused, and the party walks into the temple.
    reachDungeonDoor(game);
    int parkedIsland = -1;
    {
        auto mapTape = tapes.map();
        auto hpTape = charTapes.hp(0);
        auto mistformTape = charTapes.custom(0, mistformActive);
        auto autosaves = autosaveTape();
        auto backups = backupTape();
        auto parked = islandTape();
        auto statusTape = tapes.statusBar();
        test.startTaping();
        game.tick(); // Record the departure before the input changes it.
        std::filesystem::permissions(saves, writable & ~writeBits);
        game.pressGuiButton("Transition_Yes");
        game.skipLoadingScreen();
        std::filesystem::permissions(saves, writable);
        test.stopTaping();
        ASSERT_EQ(engine->_currentLoadedMapId, temple);
        EXPECT_EQ(mapTape, tape(island, temple));
        EXPECT_EQ(hpTape, tape(1));
        EXPECT_EQ(mistformTape, tape(true));
        EXPECT_EQ(autosaves.size(), 1);
        EXPECT_EQ(backups.size(), 1);
        ASSERT_EQ(parked.size(), 2); // The island is parked in memory even though its autosave was refused.
        parkedIsland = parked.back();
        EXPECT_CONTAINS(statusTape, std::string("MM8 save could not be confirmed."));
    }

    // The temple's exit writes the next autosave, which carries the island the refused autosave left in memory.
    standFacing(game, 501);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    {
        auto mapTape = tapes.map();
        auto timeTape = tapes.time();
        auto autosaves = autosaveTape();
        auto backups = backupTape();
        test.startTaping();
        game.tick(); // Record the departure. The open dialog keeps the clock stopped.
        game.pressGuiButton("Transition_Yes");
        game.skipLoadingScreen();
        test.stopTaping();
        ASSERT_EQ(engine->_currentLoadedMapId, island);
        EXPECT_EQ(mapTape, tape(temple, island));
        ASSERT_EQ(autosaves.size(), 2);
        EXPECT_EQ(backups, tape(backups.front(), autosaves.front()));
        const auto departure = readAutosave();
        ASSERT_TRUE(departure);
        EXPECT_EQ(departure->session->header().mapName(), "d05.blv");
        EXPECT_EQ(departure->session->party().playing_time, timeTape.front());
        EXPECT_EQ(departure->session->party().pCharacters[0].health, 1);
        EXPECT_TRUE(mistformActive(departure->session->party().pCharacters[0]));
        ASSERT_TRUE(departure->session->mapDeltas().contains("out01.ddm"));
        EXPECT_TRUE(departure->session->mapDeltas().at("out01.ddm").str() == deltas->at(parkedIsland));
    }
    saveClassProfile(game, true); // Ordinary arrival checkpoint satisfies the existing exact-profile reader guard.
}

GAME_TEST(MM8DoorFailureProfile, DISABLED_VerifyProfile) {
    // The temple exit's autosave loads in a new process with the wound and the buff, and the exit then reaches the island.
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    loadClassProfile(game, "autosave.mm8");
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hp(0);
    auto mistformTape = charTapes.custom(0, mistformActive);
    test.startTaping();
    game.tick(); // Record the loaded party before the input changes it.
    standFacing(game, 501);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.skipLoadingScreen();
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(temple, island));
    EXPECT_EQ(hpTape, tape(1));
    EXPECT_EQ(mistformTape, tape(true));
}
