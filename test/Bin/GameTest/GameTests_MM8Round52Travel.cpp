#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8WaterCasterTestHelpers.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "Utility/String/Ascii.h"

namespace world_connections_test {

using Connection = std::pair<MapId, MapId>;
using NamedConnections = std::set<std::pair<std::string, std::string>>;

constexpr Pointi confirmTravel = {550, 405}; // Native confirmation art of the border dialog.

static MapId outdoorMap(int number) {
    return pMapTable->GetMapInfo(fmt::format("out{:02}.odm", number));
}

static std::string mapFile(MapId map) {
    return ascii::toLower(pMapTable->pInfos[map].fileName);
}

static std::set<Connection> pairs(const std::vector<Connection> &connections) {
    return {connections.begin(), connections.end()};
}

static NamedConnections withoutWayBack(const std::set<Connection> &connections) {
    // The connections whose destination has none of the same kind back to their source.
    NamedConnections result;
    for (const auto &[source, target] : connections)
        if (!connections.contains({target, source}))
            result.emplace(mapFile(source), mapFile(target));
    return result;
}

static std::set<MapId> reachableFrom(const std::map<MapId, std::set<MapId>> &graph, MapId start) {
    std::set<MapId> result = {start};
    std::vector<MapId> pending = {start};
    while (!pending.empty()) {
        const MapId map = pending.back();
        pending.pop_back();
        const auto found = graph.find(map);
        if (found == graph.end())
            continue;
        for (MapId next : found->second)
            if (result.insert(next).second)
                pending.push_back(next);
    }
    return result;
}

static std::optional<LevelDecoration> startPoint(int arrival) {
    // The first marker of a native border arrival on the loaded map. A map without one sends the party to its origin.
    const auto type = pDecorationTable->decorationId(toString(static_cast<MapStartPoint>(arrival)));
    const auto found = std::ranges::find(pLevelDecorations, type, &LevelDecoration::uDecorationDescID);
    if (found == pLevelDecorations.end())
        return std::nullopt;
    return *found;
}

static void openBorder(EngineController &game, MapId map, int direction) {
    // Dry, nearly level edge placement is a fixture. The party then crosses with ordinary forward input.
    game.goToGame();
    game.teleportTo(map, Vec3f(0, 0, 1000), 0);
    constexpr std::array<int, 4> yaw = {90, 270, 0, 180};
    for (int tangent = -22016; tangent <= 22016; tangent += 512) {
        Vec3f point;
        if (direction < 2)
            point = Vec3f(tangent, direction == 0 ? 22450 : -22450, 0);
        else
            point = Vec3f(direction == 2 ? 22450 : -22450, tangent, 0);
        bool water = false;
        int face = -1;
        point.z = ODM_GetFloorLevel(point, &water, &face);
        if (water || face != -1)
            continue;
        Vec3f outside = point;
        if (direction < 2)
            outside.y = direction == 0 ? 22560 : -22560;
        else
            outside.x = direction == 2 ? 22560 : -22560;
        const float height = ODM_GetFloorLevel(outside, &water, &face);
        if (water || face != -1 || std::abs(height - point.z) > 32)
            continue;
        game.teleportTo(map, point, yaw[direction]);
        game.tick(2);
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 16 && current_screen_type == SCREEN_GAME; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        if (current_screen_type == SCREEN_CHANGE_LOCATION)
            return;
        game.goToGame();
    }
    throw Exception("No dry native edge accepted walking input on {} direction {}", pMapTable->pInfos[map].fileName, direction);
}

static void finishBorder(EngineController &game, MapId destination) {
    for (int frame = 0; frame < 100; ++frame) {
        if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && !pParty->isAirborne())
            return;
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
    }
    throw Exception("Border travel did not settle at {}: current {}, screen {}", pMapTable->pInfos[destination].fileName,
        pMapTable->pInfos[engine->_currentLoadedMapId].fileName, int(current_screen_type));
}

static int nearestBorder(Vec2f position) {
    // North, south, east and west, in the order of the native border table.
    const std::array<float, 4> distance = {mm8::kBorderAxisLimit - position.y, mm8::kBorderAxisLimit + position.y,
                                           mm8::kBorderAxisLimit - position.x, mm8::kBorderAxisLimit + position.x};
    return static_cast<int>(std::ranges::min_element(distance) - distance.begin());
}

static bool walkable(Vec2f from, Vec2f to) {
    // Dry ground that is never too steep for the party, all along a straight line.
    const int samples = std::max(1, static_cast<int>((to - from).length() / 16));
    for (int sample = 0; sample <= samples; ++sample) {
        const Vec2f point = from + (to - from) * (static_cast<float>(sample) / samples);
        bool water = false;
        int face = -1;
        ODM_GetFloorLevel(Vec3f(point.x, point.y, 0), &water, &face);
        if (water || pOutdoor->pTerrain.isSlopeTooHighByPos(Vec3f(point.x, point.y, 0)))
            return false;
    }
    return true;
}

static std::optional<Vec2f> straightWayOver(int direction) {
    // A point past the border nearest to the party that it can walk to in a straight line, within 1024 units of
    // straight ahead.
    const Vec2f from = pParty->pos.xy();
    const float past = mm8::kBorderAxisLimit + 72;
    for (int step = 0; step <= 16; ++step) {
        const float offset = (step + 1) / 2 * 128 * (step % 2 ? 1 : -1);
        Vec2f to = from;
        if (direction < 2) {
            to.x += offset;
            to.y = direction == 0 ? past : -past;
        } else {
            to.x = direction == 2 ? past : -past;
            to.y += offset;
        }
        if (walkable(from, to))
            return to;
    }
    return std::nullopt;
}

static void walkOver(EngineController &game, Vec2f target) {
    for (int step = 0; step < 300 && current_screen_type == SCREEN_GAME; ++step) {
        const int error = journey_test::headingError(target);
        if (std::abs(error) > 55) {
            journey_test::tap(game, error > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
            continue;
        }
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 3 && current_screen_type == SCREEN_GAME; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
    }
    if (current_screen_type != SCREEN_CHANGE_LOCATION)
        throw Exception("Walking from ({}, {}) toward ({}, {}) on {} offered no border", pParty->pos.x, pParty->pos.y, target.x, target.y,
            pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static void expectAtStartPoint(const LevelDecoration &point) {
    EXPECT_EQ(pParty->pos.xy(), point.vPosition.xy());
    EXPECT_EQ(pParty->_viewYaw, point._yawAngle);
    EXPECT_EQ(pParty->_viewPitch, 0);
}

static void openTownPortalBook(EngineController &game) {
    game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
}

static void clickTown(EngineController &game, const mm8::TownPortalTown &town) {
    const Pointi click = town.iconPos + Pointi(10, 10); // Inside the smallest town icon.
    game.moveMouse(click);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, click);
    game.tick();
}

static void waitForCasterRecovery(EngineController &game) {
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
}

static void openLearnedLloyd(EngineController &game) {
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
}

} // namespace world_connections_test

namespace wc = world_connections_test;

GAME_TEST(MM8WorldConnections, EveryCrossMapConnectionLeadsSomewhereThePartyCanComeBackFrom) {
    // Every border, door, stable, ship and Town Portal town of MM8 belongs to one world that a new party can reach all
    // of and leave again. Only the routes the data makes one-way lack a way back of their own kind.
    createClassProfileHero(game);
    const MapId start = engine->_currentLoadedMapId;
    const auto &rules = mm8::travelRules();
    std::vector<wc::Connection> borders;
    std::vector<wc::Connection> doors;
    std::vector<wc::Connection> transport;
    int moves = 0;
    int sameMap = 0;
    int dormant = 0;
    for (int map = 1; map <= mm8::kBorderMapCount; ++map)
        for (const auto &route : rules.borders[map - 1])
            if (route.map)
                borders.emplace_back(wc::outdoorMap(map), wc::outdoorMap(route.map));
    std::set<int> listedHouses;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &name = pMapTable->pInfos[map].fileName;
        const std::string file = wc::mapFile(map);
        if (!file.ends_with(".odm") && !file.ends_with(".blv"))
            continue;
        auto program = EvtProgram::load(engine->resources()->eventsData(name.substr(0, name.size() - 4) + ".evt"), GameTitle::MM8);
        std::set<int> events;
        for (const auto &trigger : program.enumerateTriggers(EVENT_MoveToMap))
            events.insert(trigger.eventId);
        for (const auto &trigger : program.enumerateTriggers(EVENT_SpeakInHouse))
            events.insert(trigger.eventId);
        for (int event : events) {
            for (const EvtInstruction &ir : program.function(event)) {
                if (ir.opcode == EVENT_MoveToMap) {
                    ++moves;
                    if (ir.str.starts_with('0')) {
                        ++sameMap;
                        continue;
                    }
                    const MapId target = pMapTable->GetMapInfo(ir.str);
                    EXPECT_NE(target, MAP_INVALID) << file << " event " << event;
                    doors.emplace_back(map, target);
                } else if (ir.opcode == EVENT_SpeakInHouse) {
                    const int index = std::to_underlying(ir.data.house_id) - mm8::kFirstTransportHouse;
                    if (index < 0 || index >= mm8::kTransportHouseCount || !listedHouses.insert(index).second)
                        continue;
                    const auto &choices = rules.houseRoutes[index];
                    for (int choice = 0; choice < mm8::kTransportChoiceCount; ++choice) {
                        if (choices[choice] == mm8::kNoTransportRoute || (choice > 0 && choices[choice] == choices[choice - 1]))
                            continue; // An empty choice, or the one above it again.
                        const auto &route = rules.routes[choices[choice]];
                        if (std::ranges::find(route.days, true) == route.days.end()) {
                            ++dormant;
                            continue;
                        }
                        transport.emplace_back(map, static_cast<MapId>(route.map));
                    }
                }
            }
        }
    }

    EXPECT_EQ(borders.size(), 28);
    EXPECT_EQ(moves, 144);
    EXPECT_EQ(sameMap, 19);
    EXPECT_EQ(doors.size(), 125);
    EXPECT_EQ(transport.size(), 28);
    EXPECT_EQ(dormant, 2);

    const auto borderPairs = wc::pairs(borders);
    const auto doorPairs = wc::pairs(doors);
    const auto transportPairs = wc::pairs(transport);
    EXPECT_EQ(borderPairs.size(), 16);
    EXPECT_EQ(doorPairs.size(), 107);
    EXPECT_EQ(transportPairs.size(), 26);
    EXPECT_EQ(wc::withoutWayBack(borderPairs), wc::NamedConnections());
    EXPECT_EQ(wc::withoutWayBack(doorPairs), wc::NamedConnections({{"d42.blv", "out02.odm"}})); // The Arena's exit.
    EXPECT_EQ(wc::withoutWayBack(transportPairs), wc::NamedConnections({{"out02.odm", "d42.blv"}, {"out03.odm", "out06.odm"},
        {"out04.odm", "out02.odm"}, {"out04.odm", "out03.odm"}, {"out05.odm", "d42.blv"}, {"out13.odm", "out01.odm"}}));

    std::map<MapId, std::set<MapId>> world;
    for (const auto *kind : {&borderPairs, &doorPairs, &transportPairs})
        for (const auto &[source, target] : *kind)
            world[source].insert(target);
    std::set<wc::Connection> all;
    for (const auto *kind : {&borderPairs, &doorPairs, &transportPairs})
        all.insert(kind->begin(), kind->end());
    EXPECT_EQ(all.size(), 140);
    const auto reached = wc::reachableFrom(world, start);
    EXPECT_EQ(reached.size(), 60);
    for (const auto &[source, target] : all) {
        EXPECT_TRUE(reached.contains(source)) << wc::mapFile(source);
        EXPECT_TRUE(wc::reachableFrom(world, target).contains(source)) << wc::mapFile(source) << " to " << wc::mapFile(target);
    }
    for (const auto &town : rules.townPortal)
        EXPECT_TRUE(reached.contains(static_cast<MapId>(town.map))) << town.map;
}

GAME_TEST(MM8WorldConnections, WalkingBackFromABorderArrivalCrossesTheBorderItCameOver) {
    // A party that walks over a border, turns round where it arrives and walks back over the nearest border comes home
    // over the same connection, eating a day's food for each day on the road both ways.
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    const auto &rules = mm8::travelRules();
    auto maps = tapes.map();
    auto food = tapes.food();
    auto deaths = tapes.deaths();
    test.startTaping();
    std::vector<MapId> expectedMaps = {engine->_currentLoadedMapId};
    std::vector<int> expectedFood = {pParty->GetFood()};
    const auto expectMap = [&](MapId map) {
        if (expectedMaps.back() != map)
            expectedMaps.push_back(map);
    };
    const auto expectFood = [&](int amount) {
        if (expectedFood.back() != amount)
            expectedFood.push_back(amount);
    };
    int walked = 0;
    int cleared = 0;
    int blocked = 0;
    for (int map = 1; map <= mm8::kBorderMapCount; ++map) {
        for (int direction = 0; direction < 4; ++direction) {
            const auto &route = rules.borders[map - 1][direction];
            if (!route.map)
                continue;
            SCOPED_TRACE(fmt::format("out{:02}.odm direction {}", map, direction));
            const MapId source = wc::outdoorMap(map);
            const MapId destination = wc::outdoorMap(route.map);
            engine->config->debug.NoDamage.setValue(true); // Protection for the placed first edge only.
            wc::openBorder(game, source, direction);
            expectMap(source);
            pParty->SetFood(route.travelDays); // Food fixture for the road out.
            expectFood(route.travelDays);
            game.pressAndReleaseButton(BUTTON_LEFT, wc::confirmTravel);
            wc::finishBorder(game, destination);
            expectMap(destination);
            expectFood(0);
            if (!wc::startPoint(route.arrival)) {
                ++cleared; // The party stands at the map's origin, far from any border.
                continue;
            }
            engine->config->debug.NoDamage.setValue(false);
            settleOnArrivalFloor(game);
            const int back = wc::nearestBorder(pParty->pos.xy());
            const auto &reverse = rules.borders[route.map - 1][back];
            ASSERT_EQ(reverse.map, map);
            const auto way = wc::straightWayOver(back);
            if (!way) {
                ++blocked;
                continue;
            }
            pParty->SetFood(reverse.travelDays); // Food fixture for the road home.
            expectFood(reverse.travelDays);
            wc::walkOver(game, *way);
            game.pressAndReleaseButton(BUTTON_LEFT, wc::confirmTravel);
            wc::finishBorder(game, source);
            expectMap(source);
            expectFood(0);
            const auto home = wc::startPoint(reverse.arrival);
            ASSERT_TRUE(home);
            wc::expectAtStartPoint(*home);
            for (const auto &member : pParty->pCharacters) {
                EXPECT_EQ(member.health, member.GetMaxHealth());
                EXPECT_FALSE(member.conditions.has(CONDITION_WEAK));
            }
            ++walked;
        }
    }
    test.stopTaping();
    EXPECT_EQ(maps, AccessibleVector<MapId>(expectedMaps.begin(), expectedMaps.end()));
    EXPECT_EQ(food, AccessibleVector<int>(expectedFood.begin(), expectedFood.end()));
    EXPECT_EQ(deaths, tape(0));
    EXPECT_EQ(walked, 23);
    EXPECT_EQ(cleared, 4); // Alvar has no north marker, Shadowspire no east one and Garrote Gorge no west one.
    EXPECT_EQ(blocked, 1); // Murmurwoods' south arrival sits below slopes too steep to climb straight to its border.
}

GAME_TEST(MM8WorldConnections, TownPortalReachesEveryNativeTownFromAnotherMap) {
    // Each of MM8's six Town Portal towns, picked in the book on another map, puts the party at its native point there.
    createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
    const auto &rules = mm8::travelRules();
    const MapId island = engine->_currentLoadedMapId;
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ASSERT_EQ(island, pMapTable->GetMapInfo("out01.odm"));
    for (const auto &town : rules.townPortal)
        pParty->_questBits.set(static_cast<QuestBit>(town.questBit)); // Every town's fountain.
    auto maps = tapes.map();
    test.startTaping();
    std::vector<MapId> expectedMaps = {island};
    for (const auto &town : rules.townPortal) {
        const MapId destination = static_cast<MapId>(town.map);
        SCOPED_TRACE(wc::mapFile(destination));
        const MapId source = destination == island ? ravenshore : island;
        if (engine->_currentLoadedMapId != source) {
            const Vec3f stand = source == island ? Vec3f(3560, 7696, 544) : rules.townPortal[1].pos.toFloat(); // Open ground.
            game.teleportTo(source, stand, 0);
            expectedMaps.push_back(source);
        }
        game.goToGame();
        wc::waitForCasterRecovery(game);
        pParty->pCharacters[0].mana = 100; // Mana fixture, each town pays its own fare.
        wc::openTownPortalBook(game);
        ASSERT_TRUE(pGUIWindow_CurrentMenu);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        wc::clickTown(game, town);
        game.skipLoadingScreen();
        game.tick();
        expectedMaps.push_back(destination);
        EXPECT_EQ(engine->_currentLoadedMapId, destination);
        EXPECT_EQ(pParty->pos.xy(), town.pos.toFloat().xy());
        EXPECT_EQ(pParty->_viewYaw, town.yaw);
        EXPECT_EQ(pParty->_viewPitch, town.pitch);
        EXPECT_EQ(pParty->pCharacters[0].mana, 80);
        settleOnArrivalFloor(game);
        expectStandingOnFloor();
    }
    test.stopTaping();
    EXPECT_EQ(maps, AccessibleVector<MapId>(expectedMaps.begin(), expectedMaps.end()));
}

GAME_TEST(MM8WorldConnections, LloydsBeaconSetOutdoorsIsRecalledFromADungeon) {
    // A beacon set on Ravenshore's open ground and recalled from the Abandoned Temple puts the party back on that ground,
    // facing the way it faced.
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const Vec3f ground = mm8::travelRules().townPortal[1].pos.toFloat(); // Ravenshore's Town Portal point.
    game.teleportTo(ravenshore, ground, 90);
    game.goToGame();
    settleOnArrivalFloor(game);
    auto maps = tapes.map();
    auto beacon = charTapes.hasBeacon(0, 0);
    test.startTaping();

    ASSERT_NO_FATAL_FAILURE(wc::openLearnedLloyd(game));
    game.pressGuiButton("LloydsBook_Slot0");
    game.tick();
    game.tick(); // The book closes on the frame after the beacon is set.
    wc::waitForCasterRecovery(game);
    game.teleportTo(temple, Vec3f(-3008, -1696, 2464), 90); // Where the temple door puts the party.
    ASSERT_NO_FATAL_FAILURE(wc::openLearnedLloyd(game));
    game.pressGuiButton("LloydsBook_RecallTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot0");
    game.skipLoadingScreen();
    settleOnArrivalFloor(game);

    EXPECT_EQ(maps, tape(ravenshore, temple, ravenshore));
    EXPECT_EQ(beacon, tape(false, true));
    EXPECT_EQ(pParty->pos.xy(), ground.xy());
    EXPECT_EQ(pParty->_viewYaw, 512);
    EXPECT_EQ(pParty->_viewPitch, 0);
    expectStandingOnFloor();
}
