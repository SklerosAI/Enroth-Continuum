#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "BookshelfForTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"

static constexpr int scrollShelf = 451; // Keeps its count in map variable 39.
static constexpr int emptiedShelf = 452; // Keeps its count in map variable 40.

struct ShelfCounts {
    int scrollCount = 0;
    int emptiedCount = 0;
    bool operator==(const ShelfCounts &) const = default;
};

static void PrintTo(const ShelfCounts &counts, std::ostream *stream) {
    *stream << "{" << counts.scrollCount << ", " << counts.emptiedCount << "}";
}

static std::optional<ShelfCounts> liveShelfCounts() {
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("d40.blv"))
        return std::nullopt;
    return ShelfCounts{engine->_persistentVariables.mapVars[39], engine->_persistentVariables.mapVars[40]};
}

static ShelfCounts savedShelfCounts(std::string_view name) {
    // The counts in the library's parked map inside the save. Every save of this profile is made on Dagger Wound.
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Bookshelf proof requires its valid primary slot, not backup fallback");
    if (candidate->session->indoors())
        throw Exception("Bookshelf proof expects a save made on Dagger Wound");
    auto base = std::make_unique<IndoorLocation_MM8>();
    auto delta = std::make_unique<IndoorDelta_MM8>();
    decodeMM8IndoorBase(resources.originalGames.read("d40.blv"), base.get());
    decodeMM8IndoorDelta(candidate->session->mapDeltas().at("d40.dlv"), *base, delta.get());
    return ShelfCounts{delta->eventVariables.mapVars[39], delta->eventVariables.mapVars[40]};
}

static void beginShelfProcess() {
    // Fortune's Turn off, so both shelves run their own script.
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    engine->config->debug.NoActors.setValue(false); // An MM8 save or load refuses a world without its actors.
}

static void clickLibraryShelf(EngineController &game, int eventId) {
    // Stands in front of the shelf's face, aims at it and clicks it once.
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId != eventId || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            for (int distance : {100, 180, 250, 320}) {
                const Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance, floor + 1);
                if (!pIndoor->GetSector(stand))
                    continue; // This side is inside a wall.
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(faceId);
                } catch (const Exception &) {
                    continue; // Something stands between the party and the face.
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
                    continue; // Visible but out of reach.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(2); // The shelf event runs on the frame after the click.
                return;
            }
        }
    }
    throw Exception("No reachable face of event {}", eventId);
}

static void takeLibraryScroll(EngineController &game, int eventId) {
    // Clicks a shelf that still has scrolls and takes the first of its five scroll branches.
    bookshelf_test::ScopedBookshelfRng random({0});
    clickLibraryShelf(game, eventId);
    EXPECT_TRUE(random.consumed());
}

static void clickEmptyShelf(EngineController &game, int eventId) {
    bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
    clickLibraryShelf(game, eventId);
    EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8BookshelfProfile, DISABLED_WriteProfile) {
    // Uplifted Library shelf counts left behind on Dagger Wound must reach an ordinary Save menu save in the library's
    // parked map.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    beginShelfProcess();
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId library = pMapTable->GetMapInfo("d40.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, library)); // The library door on Dagger Wound.
    auto counts = tapes.custom(liveShelfCounts);
    auto scrolls = tapes.totalItemCount(ITEM_TYPE_SPELL_SCROLL);
    test.startTaping();
    game.tick();
    takeLibraryScroll(game, scrollShelf);
    for (int click = 0; click < 3; ++click)
        takeLibraryScroll(game, emptiedShelf);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island)); // The library's exit.
    test.stopTaping();
    const int first = scrolls.front();
    EXPECT_EQ(counts, tape<std::optional<ShelfCounts>>(ShelfCounts{0, 0}, ShelfCounts{1, 0}, ShelfCounts{1, 1},
                                                      ShelfCounts{1, 2}, ShelfCounts{1, 3}, std::nullopt));
    EXPECT_EQ(scrolls, tape(first, first + 1, first + 2, first + 3, first + 4));
    saveClassProfile(game, true);
    EXPECT_EQ(savedShelfCounts("save000.mm8"), (ShelfCounts{1, 3}));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8BookshelfProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the save on Dagger Wound and walks back into the library. The first shelf still has two
    // scrolls left, the emptied shelf refuses, and the new counts quicksave on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_EQ(savedShelfCounts("save000.mm8"), (ShelfCounts{1, 3}));
    loadClassProfile(game, "save000.mm8");
    beginShelfProcess();
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId library = pMapTable->GetMapInfo("d40.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_GT(pMapTable->pInfos[library].respawnIntervalDays, 0);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, library));
    const std::string empty = statusTexts(EVT_SOURCE_MAP, emptiedShelf).at(0);
    auto counts = tapes.custom(liveShelfCounts);
    auto scrolls = tapes.totalItemCount(ITEM_TYPE_SPELL_SCROLL);
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    takeLibraryScroll(game, scrollShelf);
    clickEmptyShelf(game, emptiedShelf);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
    test.stopTaping();
    const int first = scrolls.front();
    EXPECT_EQ(counts, tape<std::optional<ShelfCounts>>(ShelfCounts{1, 3}, ShelfCounts{2, 3}, ShelfCounts{2, 4}, std::nullopt));
    EXPECT_EQ(scrolls, tape(first, first + 1));
    EXPECT_CONTAINS(status, empty);
    quicksave(game);
    EXPECT_EQ(savedShelfCounts("quicksave0.mm8"), (ShelfCounts{2, 4}));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8BookshelfProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process loads the quicksave and finds both counts kept in the library, and rewrites neither save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    ASSERT_EQ(savedShelfCounts("quicksave0.mm8"), (ShelfCounts{2, 4}));
    loadClassProfile(game, "quicksave0.mm8");
    beginShelfProcess();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, pMapTable->GetMapInfo("d40.blv")));
    EXPECT_EQ(liveShelfCounts(), (ShelfCounts{2, 4}));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
