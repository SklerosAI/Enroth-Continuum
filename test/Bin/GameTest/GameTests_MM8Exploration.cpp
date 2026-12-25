#include <algorithm>
#include <array>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8RecoveryTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

static constexpr int brazierRoom = 11; // The Abandoned Temple's brazier room, lit by its eight braziers alone.
static constexpr int brazierDoor = 63; // The room's double door, which lights all eight.
static constexpr int firstBrazier = 102; // Switches light group 1 and the brazier face with cog 1.
static constexpr int secretPanel = 13; // A secret wall panel of the temple, which opens door 3.
static constexpr int secretDoor = 3;
static constexpr int outpostSwitch = 14; // The Pirate Outpost's secret wall switch, which works doors 4 and 5.
static constexpr int islandFern = 96; // Index of a fern among Dagger Wound Island's decorations.
static constexpr int islandPalm = 688; // And of a palm.
static constexpr QuestBit pirateLeaderKilled = static_cast<QuestBit>(6); // Dagger Wound shows the Pirate Outpost once its leader is dead or the council has sent the party after the Regnan fleet.

static void createExplorationParty(EngineController &game) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
}

static bool onMap(std::string_view map) {
    return engine->_currentLoadedMapId == pMapTable->GetMapInfo(map);
}

static int faceOfEvent(int event) {
    const auto found = std::ranges::find(pIndoor->faces, event, &BLVFace::eventId);
    if (found == pIndoor->faces.end())
        throw Exception("No face of event {} on {}", event, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    return found - pIndoor->faces.begin();
}

static DoorState indoorDoor(int doorId) {
    const auto found = std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId);
    if (found == pIndoor->doors.end())
        throw Exception("No door {} on {}", doorId, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    return found->state;
}

static void settleDoor(EngineController &game, int doorId) {
    for (int frame = 0; frame < 300 && indoorDoor(doorId) != DOOR_OPEN && indoorDoor(doorId) != DOOR_CLOSED; ++frame)
        game.tick(); // The door slides to its other end.
    ASSERT_TRUE(indoorDoor(doorId) == DOOR_OPEN || indoorDoor(doorId) == DOOR_CLOSED);
}

static int litBraziers() {
    if (!onMap("d05.blv") || uCurrentlyLoadedLevelType != LEVEL_INDOOR)
        return -1;
    return static_cast<int>(litSectorLights(std::array{brazierRoom}).size());
}

static int cellState(Pointi cell) {
    // 2 for a cell the map shows uncovered, 1 for one it shows glimpsed, 0 for one it leaves black.
    if (pOutdoor->IsMapCellFullyRevealed(cell.x, cell.y))
        return 2;
    return pOutdoor->IsMapCellPartiallyRevealed(cell.x, cell.y) ? 1 : 0;
}

static void lookOnce(EngineController &game, TestController &test) {
    test.startTaping();
    game.tick();
    test.stopTaping();
}

GAME_TEST(MM8Exploration, IslandUncoversSevenCellsAroundThePartyAndGlimpsesNine) {
    // Outdoors the map uncovers every cell within seven cells of the party and glimpses the cells out to nine, going by
    // distance alone.
    engine->config->debug.NoActors.setValue(true); // The map is about where the party stands.
    createClassProfileHero(game);
    static constexpr std::array<Pointi, 4> directions = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    static constexpr std::array<int, 4> distances = {7, 8, 9, 11};
    auto ring = tapes.custom([] {
        const Pointi party = worldToGrid(pParty->pos) - Pointi(20, 20); // The map's cells start 20 grid cells in.
        std::array<int, directions.size() * distances.size()> result = {};
        for (size_t i = 0; i < result.size(); ++i)
            result[i] = cellState(party + directions[i / distances.size()] * distances[i % distances.size()]);
        return result;
    });
    test.startTaping();
    game.tick();
    test.stopTaping();
    EXPECT_EQ(ring, tape(std::array{2, 1, 1, 0, 2, 1, 1, 0, 2, 1, 1, 0, 2, 1, 1, 0}));
}

GAME_TEST(MM8Exploration, TempleMapsTheBrazierRoomOnlyOnceThePartyHasItInSight) {
    // Indoors the map grows by sight. The Abandoned Temple's brazier room is off the map book at the entrance, and
    // standing in it puts its braziers and walls on the map.
    engine->config->debug.NoActors.setValue(true); // The map is about what the party sees.
    createExplorationParty(game);
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    auto segments = tapes.lineSegments();
    walkThroughTempleDoor(game, temple);
    const int brazier = faceOfEvent(firstBrazier);
    auto seen = tapes.custom([brazier] { return onMap("d05.blv") && (pIndoor->faces[brazier].attributes & FACE_SeenByParty); });
    const auto entrance = mapBookWalls(game, test, segments);
    game.teleportTo(temple, {6656, 2432, -480}, 180); // Fixture: the middle of the brazier room, facing its door.
    ASSERT_EQ(pIndoor->GetSector(pParty->pos), brazierRoom);
    const auto room = mapBookWalls(game, test, segments);
    EXPECT_EQ(seen, tape(false, true));
    EXPECT_FALSE(entrance.empty());
    EXPECT_GT(room.size(), entrance.size());
    EXPECT_TRUE(drawsAll(room, entrance));
}

GAME_TEST(MM8Exploration, TempleBraziersLightAtTheirDoorAndGoOutAtTheirOwnClick) {
    // The temple's double door lights eight braziers. Clicking one toggles its light, and returning resets an unfinished room.
    engine->config->debug.NoActors.setValue(true); // The room is about its lights.
    createExplorationParty(game);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    walkThroughTempleDoor(game, temple);
    const int brazier = faceOfEvent(firstBrazier);
    auto lit = tapes.custom([] { return litBraziers(); });
    auto texture = tapes.custom([brazier] {
        return onMap("d05.blv") ? ascii::toLower(pIndoor->faces[brazier].GetTexture()->name()) : std::string();
    });
    auto counter = tapes.custom([] { return engine->_persistentVariables.mapVars[10]; }); // The door and each brazier put out count here.
    test.startTaping();
    game.tick();
    useEventFace(game, brazierDoor, [] { return engine->_persistentVariables.mapVars[10] == 1; });
    const DungeonFaceInput input = useEventFace(game, firstBrazier, [] { return engine->_persistentVariables.mapVars[10] == 2; });
    repeatDungeonFaceInput(game, input);
    test.stopTaping();
    walkThroughTempleDoor(game, island);
    walkThroughTempleDoor(game, temple);
    lookOnce(game, test);
    EXPECT_EQ(lit, tape(0, 8, 7, 8, 0));
    EXPECT_EQ(texture, tape("t65b11b", "t65b11c", "t65b11b", "t65b11c", "t65b11b")); // Dark and burning brazier.
    EXPECT_EQ(counter, tape(0, 1, 2, 1, 0));
}

GAME_TEST(MM8Exploration, TorchLightDoublesThePartysLightInTheTempleAndDaylightOutshinesIt) {
    // Torch Light doubles the party's indoor radius, including a one-unit graphics override. Daylight suppresses it.
    engine->config->debug.NoActors.setValue(true); // The light is about the party.
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::create(game));
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::spellFixture());
    const MapId island = engine->_currentLoadedMapId;
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    auto light = tapes.custom([] {
        // The party's light is the first one the frame adds.
        return pMobileLightsStack->uNumLightsActive ? static_cast<int>(pMobileLightsStack->pLights[0].uRadius) : -1;
    });
    auto torch = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active(); });
    auto mana = charTapes.mp(0);
    auto &distance = engine->config->graphics.TorchlightDistance;
    test.startTaping();
    game.tick();
    distance.setValue(801);
    game.tick();
    distance.reset();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::torch(game));
    distance.setValue(801);
    game.tick();
    distance.reset();
    game.tick();
    test.stopTaping();
    walkThroughTempleDoor(game, island);
    lookOnce(game, test);
    EXPECT_EQ(torch, tape(false, true));
    EXPECT_EQ(mana, tape(100, 99));
    EXPECT_EQ(light, tape(800, 801, 800, 1600, 1602, 1600, 0));
}

GAME_TEST(MM8Exploration, PirateOutpostShowsItsSecretsOnlyToPerceptionTwoAndItsSwitchWorksEitherWay) {
    // The Pirate Outpost marks its secret faces for a party whose best Perception is at least 2, twice the map's
    // difficulty. Its hidden wall switch works its two doors whether the party sees it marked or not.
    engine->config->debug.NoActors.setValue(true); // The secrets are about the walls.
    createExplorationParty(game);
    pParty->_questBits.set(pirateLeaderKilled); // Declared quest fixture.
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("out01.odm")); // Dagger Wound's load script puts the outpost up.
    useDungeonFace(game, 502);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo("d06.blv"));
    ASSERT_EQ(pMapTable->pInfos[engine->_currentLoadedMapId].perceptionDifficulty, 1);
    ASSERT_TRUE(pIndoor->faces[faceOfEvent(outpostSwitch)].attributes & FACE_IsSecret);
    auto marked = tapes.custom([] { return engine->IsSaturateFaces(); });
    auto doors = tapes.doorStates({4, 5});
    test.startTaping();
    for (bool perceptive : {false, true}) {
        for (Character &member : pParty->pCharacters) // Declared skill fixture.
            member.setSkillValue(SKILL_PERCEPTION, perceptive ? CombinedSkillValue(2, MASTERY_NOVICE) : CombinedSkillValue::none());
        game.tick();
        useEventFace(game, outpostSwitch, [] { return indoorDoor(4) == DOOR_OPENING || indoorDoor(4) == DOOR_CLOSING; });
        settleDoor(game, 4);
        settleDoor(game, 5);
    }
    test.stopTaping();
    EXPECT_EQ(marked, tape(false, true));
    EXPECT_EQ(doors, tape({DOOR_CLOSED, DOOR_CLOSED}, {DOOR_OPENING, DOOR_OPENING}, {DOOR_OPENING, DOOR_OPEN}, {DOOR_OPEN, DOOR_OPEN},
                          {DOOR_CLOSING, DOOR_CLOSING}, {DOOR_CLOSING, DOOR_CLOSED}, {DOOR_CLOSED, DOOR_CLOSED})); // Door 5 settles a frame first.
}

GAME_TEST(MM8Exploration, PartyWalksOverAFernButNotIntoAPalm) {
    // Ferns and other low plants on Dagger Wound Island stopped the party like trees.
    engine->config->debug.NoActors.setValue(true); // The walk is about the plants.
    createClassProfileHero(game);
    const MapId island = engine->_currentLoadedMapId;
    Vec3f plant;
    auto past = tapes.custom([&] { return pParty->pos.x > plant.x; });
    for (auto [decoration, name] : {std::pair{islandFern, "plant05"}, std::pair{islandPalm, "tree01"}}) {
        ASSERT_EQ(ascii::toLower(pDecorationTable->decoration(pLevelDecorations[decoration].uDecorationDescID)->internalName), name);
        plant = pLevelDecorations[decoration].vPosition;
        Vec3f start = plant - Vec3f(200, 0, 0);
        start.z = pOutdoor->pTerrain.heightByPos(start) + 1;
        game.teleportTo(island, start, 0); // Fixture: due west of the plant, facing it.
        test.startTaping();
        game.pressKey(PlatformKey::KEY_UP);
        float lastX = 0;
        for (int frame = 0; frame < 20 && pParty->pos.x <= plant.x && pParty->pos.x != lastX; ++frame) {
            lastX = pParty->pos.x;
            game.tick();
        }
        game.releaseKey(PlatformKey::KEY_UP);
        test.stopTaping();
    }
    EXPECT_EQ(past, tape(false, true, false));
}

GAME_TEST(MM8ExplorationProfile, DISABLED_WriteProfile) {
    // A party enters the Abandoned Temple and opens the secret door behind a wall panel. Walking out finds the island
    // still uncovered where the party started, and walking back in finds the door open and the panel still on the map.
    // The party walks out again and makes an ordinary Save menu save on the island.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createExplorationParty(game);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const Pointi start = worldToGrid(Vec3f(islandStart.x, islandStart.y, 0)) - Pointi(20, 20); // The map's cells start 20 grid cells in.
    walkThroughTempleDoor(game, temple);
    const int panel = faceOfEvent(secretPanel);
    ASSERT_TRUE(pIndoor->faces[panel].attributes & FACE_IsSecret);
    auto door = tapes.custom([] { return onMap("d05.blv") ? static_cast<int>(indoorDoor(secretDoor)) : -1; });
    auto panelSeen = tapes.custom([panel] { return onMap("d05.blv") && (pIndoor->faces[panel].attributes & FACE_SeenByParty); });
    auto startUncovered = tapes.custom([start] { return onMap("out01.odm") && pOutdoor->IsMapCellFullyRevealed(start.x, start.y); });
    useEventFace(game, secretPanel, [] { return indoorDoor(secretDoor) == DOOR_OPENING; });
    settleDoor(game, secretDoor);
    lookOnce(game, test);
    walkThroughTempleDoor(game, island);
    lookOnce(game, test);
    walkThroughTempleDoor(game, temple);
    lookOnce(game, test);
    walkThroughTempleDoor(game, island);
    saveClassProfile(game, true);
    EXPECT_EQ(door, tape(static_cast<int>(DOOR_OPEN), -1, static_cast<int>(DOOR_OPEN)));
    EXPECT_EQ(panelSeen, tape(true, false, true));
    EXPECT_EQ(startUncovered, tape(false, true, false));
}

GAME_TEST(MM8ExplorationProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the island save. The island is still uncovered where the party started, and walking into
    // the Abandoned Temple finds the secret door open and its panel on the map.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    const Pointi start = worldToGrid(Vec3f(islandStart.x, islandStart.y, 0)) - Pointi(20, 20); // The map's cells start 20 grid cells in.
    auto door = tapes.custom([] { return onMap("d05.blv") ? static_cast<int>(indoorDoor(secretDoor)) : -1; });
    auto panelSeen = tapes.custom([] { return onMap("d05.blv") && (pIndoor->faces[faceOfEvent(secretPanel)].attributes & FACE_SeenByParty); });
    auto startUncovered = tapes.custom([start] { return onMap("out01.odm") && pOutdoor->IsMapCellFullyRevealed(start.x, start.y); });
    lookOnce(game, test);
    walkThroughTempleDoor(game, temple);
    lookOnce(game, test);
    EXPECT_EQ(door, tape(-1, static_cast<int>(DOOR_OPEN)));
    EXPECT_EQ(panelSeen, tape(false, true));
    EXPECT_EQ(startUncovered, tape(true, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
