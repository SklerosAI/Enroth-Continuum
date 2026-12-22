#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8LatchTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

/**
 * Fountains that hand a party with less than 99 gold on hand and in the bank a fixed sum, twice per map refill. Each
 * keeps its count in map variable 29 of its own map.
 */
struct Fountain {
    std::string_view map;
    int event;
    int payout;
    int autonote;                       // Autonote the payout adds.
    int questBit;                       // Quest bit every click sets, 0 for none.
    bool asksForLuck;                   // Also requires base luck of 14 from the active member.
    int entry;                          // Door event into a dungeon next to the fountain.
    std::string_view dungeon;
    int exit;                           // Door event out of that dungeon back to the fountain's map.
    int doorQuestBit;                   // Quest bit the dungeon door needs, 0 for none.
};

constexpr std::array<Fountain, 3> fountains = {{
    {"out01.odm", 103, 1000, 247, 0, true, 503, "d40.blv", 501, 0},
    {"out05.odm", 101, 200, 256, 0, false, 503, "d18.blv", 501, 0},
    {"out02.odm", 104, 200, 250, 180, false, 503, "d09.blv", 501, 59},
}};

/** A lever in d18 that works once, kept in a map variable, opens a door, toggles another and summons one monster. */
struct Lever {
    int event;
    int variable;                       // Map variable that remembers the pull.
    int door;                           // Door the pull opens.
    int triggered;                      // Door the pull toggles, open in the shipped map.
};

constexpr std::array<Lever, 4> levers = {{
    {11, 9, 1, 71},
    {13, 10, 3, 73},
    {14, 11, 4, 74},
    {15, 12, 5, 75},
}};

/** A click that opens doors and makes a wall group passable, with the real door pair to leave its map and come back. */
struct WallClick {
    std::string_view map;
    int event;
    std::array<int, 4> doors;           // Doors the click opens, 0 for unused slots.
    int toggled;                        // Door each click toggles, 0 for none.
    int cog;                            // Wall group the click makes passable.
    bool startsPassable;                // Whether the shipped map already has that wall passable.
    std::string_view outside;
    int exit;
    int entry;
};

constexpr std::array<WallClick, 2> wallClicks = {{
    {"d29.blv", 13, {3, 30, 31, 32}, 0, 10, false, "elemf.odm", 501, 501},
    {"d46.blv", 71, {55, 56, 0, 0}, 71, 5, true, "out08.odm", 501, 509},
}};

/** A plate on Dagger Wound that takes a stone once, latches a quest bit and carries the party to a fixed spot. */
struct IslandGate {
    int event;
    int stone;
    int prerequisite;                   // Quest bit the first crossing needs, 0 for none.
    int latch;
    Vec2f destination;
};

constexpr std::array<IslandGate, 4> islandGates = {{
    {453, 617, 8, 1, {-21528, -1384}},
    {465, 617, 8, 1, {-12496, -9728}},
    {466, 618, 0, 2, {-13912, 14096}},
    {467, 618, 0, 2, {-18952, 8608}},
}};

static void beginLatches(EngineController &game) {
    // A new hero on Dagger Wound. Monsters stay out unless a test is about them.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoActors.setValue(true);
}

/** Where a party entering the dungeon from outside lands, as the outside map's door script places it. */
struct Arrival {
    std::string_view map;
    Vec3f position;
    int yaw;                            // In degrees.
};

constexpr std::array<Arrival, 6> arrivals = {{
    {"d10.blv", {-1024, -1626, 0}, 91}, // out02 event 504.
    {"d18.blv", {-500, -1567, -63}, 90}, // out05 event 503.
    {"d19.blv", {0, 64, 0}, 90}, // out06 event 501.
    {"d24.blv", {1, -100, -85}, 271}, // out08 event 501.
    {"d29.blv", {1, 1, 1}, 45}, // elemf event 501.
    {"d46.blv", {-21, 5, 1}, 0}, // out08 event 509.
}};

static void enterMap(EngineController &game, std::string_view map) {
    // A dungeon is entered where its door from outside puts the party. An outdoor map is entered at its origin.
    const auto arrival = std::ranges::find(arrivals, map, &Arrival::map);
    if (arrival != arrivals.end())
        game.teleportTo(pMapTable->GetMapInfo(map), arrival->position, arrival->yaw);
    else
        game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(), 0);
    game.goToGame();
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        ASSERT_NE(pIndoor->GetSector(pParty->pos), 0);
}

static void enterFromOutside(EngineController &game, int event, MapId destination) {
    // Clicks the outdoor face that runs the event, a face lying flat as well as a door, and confirms the trip.
    ASSERT_NO_FATAL_FAILURE(clickEventFace(game, event));
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    FAIL() << "The trip to " << pMapTable->pInfos[destination].fileName << " did not settle";
}

static const BLVDoor &door(int doorId) {
    const auto result = std::ranges::find(pIndoor->doors, static_cast<uint32_t>(doorId), &BLVDoor::doorId);
    if (result == pIndoor->doors.end())
        throw Exception("No door {} in the current map", doorId);
    return *result;
}

/**
 * @param map                           Map the door is in.
 * @param doorId                        Door id as the map's scripts name it.
 * @return                              Whether the door is in, or moving to, the state an open door action leads
 *                                      to, or nothing while the map and its doors are not loaded.
 */
static std::optional<bool> doorOpened(MapId map, int doorId) {
    if (engine->_currentLoadedMapId != map)
        return std::nullopt;
    const auto result = std::ranges::find(pIndoor->doors, static_cast<uint32_t>(doorId), &BLVDoor::doorId);
    if (result == pIndoor->doors.end())
        return std::nullopt; // The map id switches before the loading screen frames that load the map's doors.
    return result->state == DOOR_OPENING || result->state == DOOR_OPEN;
}

static void waitForDoor(EngineController &game, int doorId) {
    for (int frame = 0; frame < 100 && (door(doorId).state == DOOR_OPENING || door(doorId).state == DOOR_CLOSING); ++frame)
        game.tick();
    ASSERT_TRUE(door(doorId).state == DOOR_OPEN || door(doorId).state == DOOR_CLOSED);
}

static std::optional<int> doorsOpened(MapId map, std::initializer_list<int> doorIds) {
    if (engine->_currentLoadedMapId != map)
        return std::nullopt;
    int result = 0;
    for (int doorId : doorIds) {
        if (!doorId)
            continue;
        std::optional<bool> opened = doorOpened(map, doorId);
        if (!opened)
            return std::nullopt;
        result += *opened;
    }
    return result;
}

static std::optional<bool> wallPassable(MapId map, int cog) {
    // Whether every face of the wall group lets the party through.
    if (engine->_currentLoadedMapId != map || pIndoor->faces.empty())
        return std::nullopt; // The map's geometry is released in loading screen frames before the map id switches.
    return std::ranges::all_of(pIndoor->faces, [=](const BLVFace &face) {
        return face.cogNumber != cog || (face.attributes & FACE_ETHEREAL);
    });
}

static std::optional<bool> wallHidden(MapId map, int cog) {
    if (engine->_currentLoadedMapId != map || pIndoor->faces.empty())
        return std::nullopt;
    return std::ranges::all_of(pIndoor->faces, [=](const BLVFace &face) {
        return face.cogNumber != cog || (face.attributes & FACE_IsInvisible);
    });
}

static void makePartyPoor() {
    pParty->SetGold(0, true); // The party has spent what it had.
    pParty->SetBankGold(0);
}

GAME_TEST(MM8UseCountLatches, GoldFountainsPayAPoorPartyTwiceAndThenRefuse) {
    // A fountain pays a party with almost no gold, refuses a party that has money, and stops after its second payout.
    for (const Fountain &row : fountains) {
        SCOPED_TRACE(row.map);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginLatches(game));
        const MapId map = pMapTable->GetMapInfo(row.map);
        if (engine->_currentLoadedMapId != map)
            ASSERT_NO_FATAL_FAILURE(enterMap(game, row.map));
        if (row.asksForLuck)
            pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = std::max(pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK], 14);
        makePartyPoor();
        const std::string refusal = statusTexts(EVT_SOURCE_MAP, row.event).at(0);
        auto gold = tapes.gold();
        auto count = tapes.custom([=] { return mapVariable(map, 29); });
        auto autonote = tapes.custom([=] { return pParty->hasAutonote(row.autonote); });
        auto questBit = tapes.custom([=] { return row.questBit && pParty->_questBits[static_cast<QuestBit>(row.questBit)]; });
        auto status = tapes.statusBar();
        test.startTaping();
        game.tick();
        clickEvent(game, row.event);
        clickEvent(game, row.event); // Refused, the party has the payout on hand.
        pParty->SetGold(0, true); // The party spends the payout.
        clickEvent(game, row.event);
        pParty->SetGold(0, true);
        clickEvent(game, row.event); // Refused, the fountain has paid twice.
        test.stopTaping();
        EXPECT_EQ(gold, tape(0, row.payout, 0, row.payout, 0));
        EXPECT_EQ(count, tape<std::optional<int>>(0, 1, 2));
        EXPECT_EQ(autonote, tape(false, true));
        EXPECT_EQ(questBit, row.questBit ? tape(false, true) : tape(false));
        EXPECT_CONTAINS(status, refusal);
    }
}

GAME_TEST(MM8UseCountLatches, FountainCountSurvivesTheDoorAndOnlyARefillResetsIt) {
    // A fountain keeps its count while the party walks into the dungeon next door and back the same day. Only a refill
    // of the fountain's map lets it pay again.
    for (const Fountain &row : fountains) {
        SCOPED_TRACE(row.map);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginLatches(game));
        const MapId map = pMapTable->GetMapInfo(row.map);
        const MapId dungeon = pMapTable->GetMapInfo(row.dungeon);
        ASSERT_GT(pMapTable->pInfos[map].respawnIntervalDays, 0);
        if (engine->_currentLoadedMapId != map)
            ASSERT_NO_FATAL_FAILURE(enterMap(game, row.map));
        if (row.asksForLuck)
            pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = std::max(pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK], 14);
        if (row.doorQuestBit)
            pParty->_questBits.set(static_cast<QuestBit>(row.doorQuestBit)); // Quest progress fixture.
        makePartyPoor();
        auto gold = tapes.gold();
        auto count = tapes.custom([=] { return mapVariable(map, 29); });
        test.startTaping();
        game.tick();
        clickEvent(game, row.event);
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.entry, dungeon));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.exit, map));
        {
            ScopedRollback refill(&pMapTable->pInfos[map].respawnIntervalDays, 0u); // The map refills on the next visit.
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.entry, dungeon));
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.exit, map));
        }
        pParty->SetGold(0, true); // The party spends the payout.
        clickEvent(game, row.event);
        test.stopTaping();
        EXPECT_EQ(count, tape<std::optional<int>>(0, 1, std::nullopt, 1, std::nullopt, 0, 1));
        EXPECT_EQ(gold, tape(0, row.payout, 0, row.payout));
    }
}

GAME_TEST(MM8UseCountLatches, D18LeversSummonTheirMonsterAndOpenTheirDoorOnlyOnce) {
    // A lever in d18 opens its door, toggles a second one and summons a monster on the first pull. The second pull
    // does nothing.
    for (const Lever &row : levers) {
        SCOPED_TRACE(row.event);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        engine->config->debug.NoActors.setValue(false);
        ASSERT_NO_FATAL_FAILURE(enterMap(game, "d18.blv"));
        const MapId map = engine->_currentLoadedMapId;
        auto actors = tapes.custom([] { return static_cast<int>(std::ssize(pActors)); });
        auto pulled = tapes.custom([=] { return mapVariable(map, row.variable); });
        auto opened = tapes.custom([=] { return doorOpened(map, row.door); });
        auto triggered = tapes.custom([=] { return doorOpened(map, row.triggered); });
        test.startTaping();
        game.tick();
        clickEvent(game, row.event);
        clickEvent(game, row.event);
        test.stopTaping();
        EXPECT_EQ(actors, tape(actors.front(), actors.front() + 1));
        EXPECT_EQ(pulled, tape<std::optional<int>>(0, 1));
        EXPECT_EQ(opened, tape<std::optional<bool>>(false, true));
        EXPECT_EQ(triggered, tape<std::optional<bool>>(true, false));
    }
}

GAME_TEST(MM8UseCountLatches, D18LeverDoorsStayOpenThroughTheExitUntilARefill) {
    // The four d18 levers stay pulled and their doors stay open while the party leaves through the dungeon's door and
    // comes back. A refill of the dungeon resets all four.
    ASSERT_NO_FATAL_FAILURE(beginLatches(game));
    ASSERT_NO_FATAL_FAILURE(enterMap(game, "d18.blv"));
    const MapId dungeon = engine->_currentLoadedMapId;
    const MapId outside = pMapTable->GetMapInfo("out05.odm");
    ASSERT_GT(pMapTable->pInfos[dungeon].respawnIntervalDays, 0);
    auto pulled = tapes.custom([=] {
        std::optional<int> result = mapVariable(dungeon, 9);
        for (int variable = 10; result && variable <= 12; ++variable)
            *result += *mapVariable(dungeon, variable);
        return result;
    });
    auto doors = tapes.custom([=] { return doorsOpened(dungeon, {1, 3, 4, 5}); });
    test.startTaping();
    game.tick();
    for (const Lever &row : levers)
        clickEvent(game, row.event);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside)); // The dungeon's exit.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon)); // Its door from the outside.
    clickEvent(game, levers[0].event);
    {
        ScopedRollback refill(&pMapTable->pInfos[dungeon].respawnIntervalDays, 0u); // The dungeon refills on the next visit.
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon));
    }
    test.stopTaping();
    EXPECT_EQ(pulled, tape<std::optional<int>>(0, 1, 2, 3, 4, std::nullopt, 4, std::nullopt, 0));
    EXPECT_EQ(doors, tape<std::optional<int>>(0, 1, 2, 3, 4, std::nullopt, 4, std::nullopt, 0));
}

GAME_TEST(MM8UseCountLatches, D10CrystalsAdvanceOnlyInTheirOrderAndStaySolvedThroughTheDoor) {
    // The d10 crystals count up only when they are touched in their fixed order, start over from one on a wrong
    // touch, and stay solved after the party leaves through the dungeon's door and comes back.
    ASSERT_NO_FATAL_FAILURE(beginLatches(game));
    ASSERT_NO_FATAL_FAILURE(enterMap(game, "d10.blv"));
    const MapId dungeon = engine->_currentLoadedMapId;
    const MapId outside = pMapTable->GetMapInfo("out02.odm");
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(610))); // The key its outside door asks for.
    auto count = tapes.custom([=] { return mapVariable(dungeon, 10); });
    test.startTaping();
    game.tick();
    clickEvent(game, 152); // Starts the puzzle.
    clickEvent(game, 153);
    clickEvent(game, 153); // Wrong crystal.
    for (int crystal : {153, 154, 155, 153, 155, 154, 153, 154, 153})
        clickEvent(game, crystal);
    clickEvent(game, 155);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside)); // The dungeon's exit.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 504, dungeon)); // Its door from the outside.
    clickEvent(game, 153);
    test.stopTaping();
    EXPECT_EQ(count, tape<std::optional<int>>(0, 1, 2, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, std::nullopt, 10));
}

GAME_TEST(MM8UseCountLatches, D24GatesKeepTheirOpenWallsThroughTheDoorUntilARefill) {
    // A d24 gate opens its door and makes its wall vanish, closing a rival gate. The first gate resets them all. An
    // open gate stays open through the dungeon's door and back, and only a refill closes it.
    ASSERT_NO_FATAL_FAILURE(beginLatches(game));
    ASSERT_NO_FATAL_FAILURE(enterMap(game, "d24.blv"));
    const MapId dungeon = engine->_currentLoadedMapId;
    const MapId outside = pMapTable->GetMapInfo("out08.odm");
    ASSERT_GT(pMapTable->pInfos[dungeon].respawnIntervalDays, 0);
    auto door2 = tapes.custom([=] { return doorOpened(dungeon, 2); });
    auto door3 = tapes.custom([=] { return doorOpened(dungeon, 3); });
    auto door4 = tapes.custom([=] { return doorOpened(dungeon, 4); });
    auto wall2 = tapes.custom([=] { return wallPassable(dungeon, 2); });
    auto hidden2 = tapes.custom([=] { return wallHidden(dungeon, 2); });
    auto wall3 = tapes.custom([=] { return wallPassable(dungeon, 3); });
    auto wall4 = tapes.custom([=] { return wallPassable(dungeon, 4); });
    auto started = tapes.custom([=] { return mapVariable(dungeon, 10); });
    test.startTaping();
    game.tick();
    clickEvent(game, 12);
    clickEvent(game, 13);
    clickEvent(game, 14); // Closes the gate that 13 opened.
    clickEvent(game, 11); // Resets every gate.
    clickEvent(game, 12);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside)); // The dungeon's exit.
    ASSERT_NO_FATAL_FAILURE(enterFromOutside(game, 501, dungeon)); // Its entrance on the outside, a face lying flat.
    {
        ScopedRollback refill(&pMapTable->pInfos[dungeon].respawnIntervalDays, 0u); // The dungeon refills on the next visit.
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside));
        ASSERT_NO_FATAL_FAILURE(enterFromOutside(game, 501, dungeon));
    }
    test.stopTaping();
    EXPECT_EQ(door2, tape<std::optional<bool>>(false, true, false, true, std::nullopt, true, std::nullopt, false));
    EXPECT_EQ(wall2, tape<std::optional<bool>>(false, true, false, true, std::nullopt, true, std::nullopt, false));
    EXPECT_EQ(hidden2, tape<std::optional<bool>>(false, true, false, true, std::nullopt, true, std::nullopt, false));
    EXPECT_EQ(door3, tape<std::optional<bool>>(false, true, false, std::nullopt, false, std::nullopt, false));
    EXPECT_EQ(wall3, tape<std::optional<bool>>(false, true, false, std::nullopt, false, std::nullopt, false));
    EXPECT_EQ(door4, tape<std::optional<bool>>(false, true, false, std::nullopt, false, std::nullopt, false));
    EXPECT_EQ(wall4, tape<std::optional<bool>>(false, true, false, std::nullopt, false, std::nullopt, false));
    EXPECT_EQ(started, tape<std::optional<int>>(0, 1, 0, 1, std::nullopt, 1, std::nullopt, 0));
}

GAME_TEST(MM8UseCountLatches, WallClicksKeepTheirWallsAndDoorsThroughTheDoor) {
    // A click that opens doors and lets the party through a wall can be repeated without undoing it, and what it
    // opened stays open after the party leaves the map through its door and comes back.
    for (const WallClick &row : wallClicks) {
        SCOPED_TRACE(row.map);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginLatches(game));
        ASSERT_NO_FATAL_FAILURE(enterMap(game, row.map));
        const MapId map = engine->_currentLoadedMapId;
        const MapId outside = pMapTable->GetMapInfo(row.outside);
        const int opening = static_cast<int>(std::ranges::count_if(row.doors, [](int door) { return door != 0; }));
        auto doors = tapes.custom([=] { return doorsOpened(map, {row.doors[0], row.doors[1], row.doors[2], row.doors[3]}); });
        auto toggled = tapes.custom([=] { return row.toggled ? doorOpened(map, row.toggled) : std::nullopt; });
        auto wall = tapes.custom([=] { return wallPassable(map, row.cog); });
        test.startTaping();
        game.tick();
        clickEvent(game, row.event);
        if (row.toggled)
            ASSERT_NO_FATAL_FAILURE(waitForDoor(game, row.toggled)); // A door ignores a toggle while it moves.
        clickEvent(game, row.event);
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.exit, outside));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.entry, map));
        test.stopTaping();
        EXPECT_EQ(doors, tape<std::optional<int>>(0, opening, std::nullopt, opening));
        EXPECT_EQ(toggled, row.toggled ? tape<std::optional<bool>>(false, true, false, std::nullopt, false) : tape<std::optional<bool>>(std::nullopt));
        EXPECT_EQ(wall, row.startsPassable ? tape<std::optional<bool>>(true, std::nullopt, true) :
                                             tape<std::optional<bool>>(false, true, std::nullopt, true));
    }
}

GAME_TEST(MM8UseCountLatches, D19GuardDoorsWarnOnceAndThenStayOpen) {
    // A guard door in d19 only warns the party until quest bit 19 is set. After that it warns once, opens on the second
    // click and stays open after the party leaves through the dungeon's door and comes back, where the next guard door
    // opens on the first click.
    for (bool questDone : {false, true}) {
        SCOPED_TRACE(questDone);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginLatches(game));
        if (questDone)
            pParty->_questBits.set(static_cast<QuestBit>(19)); // Quest progress fixture.
        ASSERT_NO_FATAL_FAILURE(enterMap(game, "d19.blv"));
        for (int frame = 0; frame < 100 && pParty->_delayedReactionTimer; ++frame)
            game.tick(); // A character remarks on the dungeon two seconds after the party first enters it.
        ASSERT_EQ(pParty->_delayedReactionTimer, 0_ticks);
        const MapId dungeon = engine->_currentLoadedMapId;
        const MapId outside = pMapTable->GetMapInfo("out06.odm");
        auto warned = tapes.custom([=] { return mapVariable(dungeon, 9); });
        auto doors = tapes.custom([=] { return doorsOpened(dungeon, {51, 52, 53, 54, 55, 56}); });
        auto guards = tapes.questBit(static_cast<QuestBit>(229));
        auto speech = tapes.speeches();
        test.startTaping();
        game.tick();
        for (int click = 0; click < 2; ++click) {
            clickEvent(game, 61);
            game.goToGame(); // Closes the guard's dialogue when there is one.
        }
        if (questDone) {
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside)); // The dungeon's exit.
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, dungeon)); // Its door from the outside.
            clickEvent(game, 63);
        }
        test.stopTaping();
        if (questDone) {
            EXPECT_EQ(warned, tape<std::optional<int>>(0, 1, 2, std::nullopt, 2));
            EXPECT_EQ(doors, tape<std::optional<int>>(0, 2, std::nullopt, 2, 4));
            EXPECT_EQ(guards, tape(false, true));
            EXPECT_EQ(speech.flatten(), tape(SPEECH_DOOR_LOCKED));
        } else {
            EXPECT_EQ(warned, tape<std::optional<int>>(0));
            EXPECT_EQ(doors, tape<std::optional<int>>(0));
            EXPECT_EQ(guards, tape(false));
            EXPECT_EQ(speech.flatten(), tape(SPEECH_DOOR_LOCKED, SPEECH_DOOR_LOCKED));
        }
    }
}

GAME_TEST(MM8UseCountLatches, IslandGatesTakeOneStoneAndThenCarryThePartyForFree) {
    // A Dagger Wound gate takes one stone on the first crossing and carries the party. Every later crossing carries
    // the party without taking the second stone.
    for (const IslandGate &row : islandGates) {
        SCOPED_TRACE(row.event);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginLatches(game));
        if (row.prerequisite)
            pParty->_questBits.set(static_cast<QuestBit>(row.prerequisite)); // Quest progress fixture.
        for (int copy = 0; copy < 2; ++copy)
            ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(row.stone)));
        auto stones = tapes.totalItemCount(static_cast<ItemId>(row.stone));
        auto latch = tapes.questBit(static_cast<QuestBit>(row.latch));
        auto carried = tapes.custom([=] { return (pParty->pos.xy() - row.destination).length() < 1; });
        test.startTaping();
        game.tick();
        clickEvent(game, row.event);
        clickEvent(game, row.event);
        test.stopTaping();
        EXPECT_EQ(stones, tape(2, 1));
        EXPECT_EQ(latch, tape(false, true));
        EXPECT_EQ(carried, tape(false, true, false, true));
    }
}

GAME_TEST(MM8UseCountLatches, Out13OfferingTakesItsItemAndCountsIt) {
    // The out13 offering takes the item it asks for and counts it in its map. Without the item a click only refuses.
    ASSERT_NO_FATAL_FAILURE(beginLatches(game));
    ASSERT_NO_FATAL_FAILURE(enterMap(game, "out13.odm"));
    const MapId map = engine->_currentLoadedMapId;
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(37)]); // Once set, the offering only refuses.
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(662)));
    const std::string refusal = statusTexts(EVT_SOURCE_MAP, 451).at(1);
    auto items = tapes.totalItemCount(static_cast<ItemId>(662));
    auto count = tapes.custom([=] { return mapVariable(map, 39); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEvent(game, 451);
    clickEvent(game, 451);
    test.stopTaping();
    EXPECT_EQ(items, tape(1, 0));
    EXPECT_EQ(count, tape<std::optional<int>>(0, 1));
    EXPECT_CONTAINS(status, refusal);
}

GAME_TEST(MM8UseCountLatches, EmptiedBarrelIsFullAgainAfterTheIslandRefills) {
    // An emptied barrel on Dagger Wound stays empty through a trip into the Abandoned Temple. A refill of the island
    // rolls the barrel again, and once a roll fills it the barrel gives its drink again.
    ASSERT_NO_FATAL_FAILURE(beginLatches(game));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    ASSERT_GT(pMapTable->pInfos[island].respawnIntervalDays, 0);
    const int barrel = decorationAt(Vec3f(3744, 14632, 544));
    const auto barrelFull = [=] {
        if (engine->_currentLoadedMapId != island)
            return std::optional<bool>();
        const int event = decorationEvent(barrel);
        return std::optional<bool>(!(pLevelDecorations[barrel].uFlags & LEVEL_DECORATION_INVISIBLE) && event >= 269 && event <= 275);
    };
    auto full = tapes.custom(barrelFull);
    auto stats = charTapes.custom(0, [](const Character &character) {
        int sum = 0;
        for (Attribute stat : allStatAttributes())
            sum += character._stats[stat];
        return sum;
    });
    test.startTaping();
    game.tick();
    clickDecoration(game, barrel);
    AccessibleVector<std::optional<bool>> expected = {true, false};
    // One roll in eight is the empty barrel, which the island's load hides.
    for (int refill = 0; refill < 8 && barrelFull() != true; ++refill) {
        if (refill > 0)
            expected.push_back(false);
        travel(game, 501); // The temple entrance on the island.
        {
            ScopedRollback refillGuard(&pMapTable->pInfos[island].respawnIntervalDays, 0u); // The island refills on the next visit.
            travel(game, 501); // The temple's exit back to the island.
        }
        expected.push_back(std::nullopt);
    }
    ASSERT_EQ(barrelFull(), true);
    expected.push_back(true);
    clickDecoration(game, barrel);
    expected.push_back(false);
    test.stopTaping();
    EXPECT_EQ(full, expected);
    EXPECT_EQ(stats, tape(stats.front(), stats.front() + 2, stats.front() + 4));
}
