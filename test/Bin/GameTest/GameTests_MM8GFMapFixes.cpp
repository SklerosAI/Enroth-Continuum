#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Resources/LOD.h"

#include "Utility/ScopeGuard.h"

static constexpr Vec3f kPrisonArrival(2303, -2629, 1); // On a floor of sector 11 of the Prison of the Lord of Water.
static constexpr Vec3f kNorthEastChestFront(5036, 1464, 353); // On the floor west of the Plane of Earth chest in sector 11.
static constexpr Vec3f kSouthWestChestFront(-1196, 4944, -2438); // On the floor west of the Plane of Earth chest in sector 23.
static constexpr Vec3f kFloorBesideChestView(5250, 1750, 353); // On the floor north of the Plane of Earth chest in sector 11.
static constexpr Vec3f kSouthChestFront(-1943, -3623, 65); // On the floor west of the Pirate Keep chest in sector 4.
static constexpr Vec3f kWestChestFront(-2697, 389, -191); // On the floor east of the raised Pirate Keep chest in sector 20.
static constexpr Vec3f kEepChestFront(-744, -768, -511); // On the floor west of the raised Church of Eep chest.
static constexpr Vec3f kEepChestSide(-512, -1016, -383); // On the raised floor south of the Church of Eep chest.
static constexpr ItemId kMaceOfTheSun = static_cast<ItemId>(538); // A special item, authored in Abandoned Pirate Keep chest 3.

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

static void enterMap(EngineController &game, MapId map, Vec3f arrival) {
    // Teleports into the map with no monsters and closes the arrival screen.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(map, arrival, 0);
    engine->config->debug.NoActors.setValue(false);
    game.goToGame();
}

static void clickChestFace(EngineController &game, int faceId, Vec3f stand) {
    // Stands at the point facing the face, points the mouse at it and clicks.
    const Vec3f center = pIndoor->faces[faceId].boundingBox.center();
    const Vec3f toFace = center - stand;
    const float degrees = 180 / std::numbers::pi;
    const int yaw = std::lround(std::atan2(toFace.y, toFace.x) * degrees);
    const int pitch = std::clamp<int>(std::lround(std::atan2(toFace.z - pParty->eyeLevel, toFace.xy().length()) * degrees), -20, 20);
    pParty->velocity = Vec3f();
    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
    game.pointMouseAtFace(faceId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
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

        enterMap(game, prison, kPrisonArrival); // The map rolls its chests' random items as it loads.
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
        enterMap(game, pMapTable->GetMapInfo("eleme.blv"), kNorthEastChestFront);
        auto windowTape = tapes.custom([] { return chestWindow(); });
        auto contentsTape = tapes.custom([] { return shownChestItems(); });
        test.startTaping();
        game.tick();

        clickChestFace(game, 3010, kNorthEastChestFront);
        closeChest(game);
        clickChestFace(game, 3034, kSouthWestChestFront);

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
        enterMap(game, pMapTable->GetMapInfo("eleme.blv"), kFloorBesideChestView);
        game.teleportTo(engine->_currentLoadedMapId, kFloorBesideChestView, 284, -20); // Facing the floor beside the chest.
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
        enterMap(game, pMapTable->GetMapInfo("d32.blv"), kSouthChestFront);
        auto windowTape = tapes.custom([] { return chestWindow(); });
        auto contentsTape = tapes.custom([] { return shownChestItems(); });
        test.startTaping();
        game.tick();

        clickChestFace(game, 2137, kSouthChestFront);
        closeChest(game);
        clickChestFace(game, 1919, kWestChestFront);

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
        enterMap(game, pMapTable->GetMapInfo("d46.blv"), kEepChestFront);
        auto windowTape = tapes.custom([] { return chestWindow(); });
        test.startTaping();
        game.tick();

        for (int face : {330, 331, 332}) { // The three faces of the chest's front.
            clickChestFace(game, face, kEepChestFront);
            if (chestWindow() >= 0)
                closeChest(game);
        }
        clickChestFace(game, 312, kEepChestSide);
        closeChest(game);

        EXPECT_EQ(windowTape, fixed ? tape(-1, 1, -1, 1, -1, 1, -1, 1, -1) : tape(-1, 1, -1));
    }
}

GAME_TEST(MM8GFSpecialItems, PirateKeepMaceOfTheSunShowsItsEnchantment) {
    // A special item takes its enchantment from the "of ..." name that items.txt gives it. The Mace of the Sun in an
    // Abandoned Pirate Keep chest is named for Elemental Slaying, and its popup in the chest shows that enchantment.
    createClassProfileHero(game);
    learnToDisarmEveryTrap();
    enterMap(game, pMapTable->GetMapInfo("d32.blv"), kSouthChestFront);
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto textTape = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();

    clickChestFace(game, 2137, kSouthChestFront);
    const InventoryEntry mace = vChests[3].inventory.find(kMaceOfTheSun);
    ASSERT_TRUE(mace);
    ASSERT_EQ(mace.zone(), INVENTORY_ZONE_GRID);
    const Pointi point = chestTable[vChests[3].chestTypeId].inventoryOffset + mace.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressButton(BUTTON_RIGHT, mm8ChestScreenPoint(point));
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();

    const std::string special = fmt::format("{}: {}", localization->str(LSTR_SPECIAL),
        pItemTable->specialEnchantments[ITEM_ENCHANTMENT_ELF_SLAYING].description); // MM8's Elemental Slaying is the row MM7 names Elf Slaying.
    EXPECT_EQ(windowTape, tape(-1, 3));
    EXPECT_CONTAINS(textTape.flatten(), pItemTable->items[kMaceOfTheSun].name);
    EXPECT_CONTAINS(textTape.flatten(), special);
}
