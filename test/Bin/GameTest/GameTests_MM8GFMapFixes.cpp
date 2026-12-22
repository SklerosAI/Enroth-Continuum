#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Resources/LOD.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static void startWithMapFix(EngineController &game, TestController &test, ConfigEntry<bool> *fix, bool fixed) {
    // Opens games.lod with the fix on or off and starts a new game from it.
    test.prepareForNextTest();
    fix->setValue(fixed);
    Initialize_GamesLOD_NewLOD();
    createClassProfileHero(game);
}

static void learnToDisarmEveryTrap() {
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_GRANDMASTER)); // These chests are trapped.
}

static void enterMap(EngineController &game, MapId map) {
    // Teleports into the map with no monsters.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(map, Vec3f(0, 0, 1000), 0);
    engine->config->debug.NoActors.setValue(false);
}

static void clickChestFace(EngineController &game, int first, int last) {
    // Stands before the first side face among the chest's faces that has floor in front of it, points the mouse at it
    // and clicks.
    for (int id = first; id <= last; ++id) {
        const BLVFace &face = pIndoor->faces[id];
        if (face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        const Vec3f stand(center.x + normal.x * 200, center.y + normal.y * 200, floor + 1);
        if (pIndoor->GetSector(stand) == 0)
            continue;
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, -20); // Looking down at the chest.
        game.pointMouseAtFace(id);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    throw Exception("No face from {} to {} has floor in front of it", first, last);
}

static void closeChest(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static std::vector<int> shownChestItems() {
    // Item ids in the open chest window, empty while none is open.
    std::vector<int> result;
    if (chestWindow() >= 0)
        for (InventoryEntry entry : vChests[chestWindow()].inventory.entries())
            result.push_back(std::to_underlying(entry->itemId));
    return result;
}

static std::pair<int, int> chestArtifacts() {
    // Artifacts in the indoor map's chests that a face or decoration opens, and in those that nothing opens.
    std::set<int> events;
    for (const BLVFace &face : pIndoor->faces)
        events.insert(face.eventId);
    for (const LevelDecoration &decoration : pLevelDecorations)
        events.insert(decoration.uEventID);
    std::set<int> openable;
    for (EventTrigger trigger : engine->_localEventMap.enumerateTriggers(EVENT_OpenChest))
        if (events.contains(trigger.eventId))
            openable.insert(engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.chest_id);
    std::pair<int, int> result;
    for (int chest = 0; chest < static_cast<int>(vChests.size()); ++chest)
        for (InventoryEntry entry : vChests[chest].inventory.entries())
            if (mm8::artifactCollectionIndex(entry->itemId) >= 0)
                (openable.contains(chest) ? result.first : result.second)++;
    return result;
}

GAME_TEST(MM8GFMapFixes, PrisonOfTheLordOfWaterRollsNoArtifactIntoTheChestNothingOpens) {
    // An artifact was rolled into a chest of the Prison of the Lord of Water that no face opens, and was lost for good.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8LostChestArtifact.setValue(true); Initialize_GamesLOD_NewLOD());
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(startWithMapFix(game, test, &config.FixMM8LostChestArtifact, fixed));
        auto generatedTape = tapes.custom([] { return std::ranges::count(pParty->mm8GeneratedArtifacts, true); });
        const MapId prison = pMapTable->GetMapInfo("d38.blv");
        auto chestTape = tapes.custom([prison] { return engine->_currentLoadedMapId == prison ? chestArtifacts() : std::pair(0, 0); });
        test.startTaping();
        game.tick();

        enterMap(game, prison); // The map rolls its chests' random items as it loads.
        game.tick();
        test.stopTaping();

        const auto [reachable, lost] = chestTape.back();
        EXPECT_EQ(reachable + lost, generatedTape.delta());
        EXPECT_GE(reachable, 3); // Three artifact markers in the chests the party can open.
        if (fixed)
            EXPECT_EQ(lost, 0);
        else
            EXPECT_GE(lost, 1);
    }
}

GAME_TEST(MM8GFMapFixes, PlaneOfEarthChestsOpenTheirOwnContents) {
    // Two chests in the Plane of Earth opened the same contents.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8DuplicateChests.setValue(true); Initialize_GamesLOD_NewLOD());
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(startWithMapFix(game, test, &config.FixMM8DuplicateChests, fixed));
        learnToDisarmEveryTrap();
        enterMap(game, pMapTable->GetMapInfo("eleme.blv"));
        auto windowTape = tapes.custom([] { return chestWindow(); });
        auto contentsTape = tapes.custom([] { return shownChestItems(); });
        test.startTaping();
        game.tick();

        clickChestFace(game, 3006, 3024); // The chest in the north-east.
        closeChest(game);
        clickChestFace(game, 3030, 3048); // The chest in the south-west.

        EXPECT_EQ(windowTape, tape(-1, 6, -1, fixed ? 8 : 6));
        ASSERT_EQ(contentsTape.size(), 4);
        if (fixed)
            EXPECT_NE(contentsTape[1], contentsTape[3]);
        else
            EXPECT_EQ(contentsTape[1], contentsTape[3]);
    }
}

GAME_TEST(MM8GFMapFixes, PlaneOfEarthFloorBesideTheChestOpensNothing) {
    // The floor beside the north-east chest in the Plane of Earth opened that chest.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8DuplicateChests.setValue(true); Initialize_GamesLOD_NewLOD());
    constexpr int floor = 3025;
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(startWithMapFix(game, test, &config.FixMM8DuplicateChests, fixed));
        learnToDisarmEveryTrap();
        enterMap(game, pMapTable->GetMapInfo("eleme.blv"));
        game.teleportTo(engine->_currentLoadedMapId, Vec3f(5250, 1750, 353), 284, -20); // North of the chest, facing the floor beside it.
        auto windowTape = tapes.custom([] { return chestWindow(); });
        test.startTaping();
        game.tick();

        game.pointMouseAtFace(floor);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();

        EXPECT_EQ(windowTape, fixed ? tape(-1) : tape(-1, 6));
    }
}

GAME_TEST(MM8GFMapFixes, AbandonedPirateKeepChestsOpenTheirOwnContents) {
    // Two chests in the Abandoned Pirate Keep opened the same contents, and the chest of the second was left empty.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8DuplicateChests.setValue(true); Initialize_GamesLOD_NewLOD());
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(startWithMapFix(game, test, &config.FixMM8DuplicateChests, fixed));
        learnToDisarmEveryTrap();
        enterMap(game, pMapTable->GetMapInfo("d32.blv"));
        auto windowTape = tapes.custom([] { return chestWindow(); });
        auto contentsTape = tapes.custom([] { return shownChestItems(); });
        test.startTaping();
        game.tick();

        clickChestFace(game, 2133, 2148); // The chest in the south.
        closeChest(game);
        clickChestFace(game, 1915, 1930); // The chest in the west.

        EXPECT_EQ(windowTape, tape(-1, 3, -1, fixed ? 14 : 3));
        ASSERT_EQ(contentsTape.size(), 4);
        EXPECT_FALSE(contentsTape[3].empty());
        if (fixed)
            EXPECT_NE(contentsTape[1], contentsTape[3]);
        else
            EXPECT_EQ(contentsTape[1], contentsTape[3]);
    }
}

GAME_TEST(MM8GFMapFixes, ChurchOfEepChestFrontOpensTheChest) {
    // The front of the chest in the Church of Eep didn't react to the mouse.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8ChestFrontClick.setValue(true); Initialize_GamesLOD_NewLOD());
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        ASSERT_NO_FATAL_FAILURE(startWithMapFix(game, test, &config.FixMM8ChestFrontClick, fixed));
        learnToDisarmEveryTrap();
        enterMap(game, pMapTable->GetMapInfo("d46.blv"));
        auto windowTape = tapes.custom([] { return chestWindow(); });
        test.startTaping();
        game.tick();

        for (int face : {330, 331, 332, 312}) { // The three faces of the chest's front, then its side.
            clickChestFace(game, face, face);
            if (chestWindow() >= 0)
                closeChest(game);
        }

        EXPECT_EQ(windowTape, fixed ? tape(-1, 1, -1, 1, -1, 1, -1, 1, -1) : tape(-1, 1, -1));
    }
}
