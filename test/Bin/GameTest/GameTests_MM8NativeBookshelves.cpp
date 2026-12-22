#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "BookshelfForTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

static void beginNativeShelves(EngineController &game) {
    // A new hero on Dagger Wound with Fortune's Turn off, so every shelf runs its own script.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    engine->config->debug.NoActors.setValue(true);
}

static void enterShelfMap(EngineController &game, std::string_view map) {
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(), 0);
    game.goToGame();
}

static bool aimAtShelfFace(EngineController &game, int faceId) {
    // Stands in front of the face, aims at it and returns whether a click would reach it.
    const BLVFace &face = pIndoor->faces[faceId];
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
            if (engine->PickMouseForInteraction().pid == Pid::face(faceId))
                return true;
        }
    }
    return false;
}

static void clickShelf(EngineController &game, int eventId, int skippedFaces = 0) {
    // Clicks a face that runs the event once, passing over the first skippedFaces faces the party can reach.
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId != eventId || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!aimAtShelfFace(game, faceId) || skippedFaces-- > 0)
            continue;
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        return;
    }
    throw Exception("No reachable face of event {} is left to click", eventId);
}

static void takeLibraryScroll(EngineController &game, int eventId) {
    // Clicks an Uplifted Library shelf that still has scrolls and takes the first of its five scroll branches.
    bookshelf_test::ScopedBookshelfRng random({0});
    clickShelf(game, eventId);
    EXPECT_TRUE(random.consumed());
}

GAME_TEST(MM8NativeBookshelves, ShelvesWithoutARewardGiveNothingOnAnyClick) {
    // The empty shelves of d09 and d16 and the bare shelves of the Uplifted Library hand out nothing, however often
    // they are clicked. The library's bare shelves only say that nothing was found.
    struct QuietShelves {
        std::string_view map;
        std::initializer_list<int> events;
    };
    const std::array<QuietShelves, 3> rows = {{
        {"d09.blv", {459, 460, 461, 462, 463, 464, 465, 466, 467, 468, 469, 470, 471}},
        {"d16.blv", {402}},
        {"d40.blv", {463}}, // One script behind 78 shelf faces.
    }};
    ASSERT_NO_FATAL_FAILURE(beginNativeShelves(game));
    enterShelfMap(game, rows[0].map);
    auto items = tapes.totalItemCount();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    for (const QuietShelves &row : rows) {
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(row.map))
            enterShelfMap(game, row.map);
        for (int event : row.events) {
            for (int click = 0; click < 2; ++click)
                ASSERT_NO_FATAL_FAILURE(clickShelf(game, event));
        }
    }
    const std::string nothing = statusTexts(EVT_SOURCE_MAP, 463).at(0);
    EXPECT_EQ(items, tape(items.front()));
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_CONTAINS(status, nothing);
}

GAME_TEST(MM8NativeBookshelves, SecretShelfOpensItsDoorOnlyOnceItsQuestBitIsSet) {
    // d09's shelf 12 opens the secret door behind it only after quest bit 13 is set. Before that the active member
    // says the door is locked and the door stays shut.
    ASSERT_NO_FATAL_FAILURE(beginNativeShelves(game));
    enterShelfMap(game, "d09.blv");
    auto door = tapes.doorState(2);
    auto speech = tapes.speeches();
    auto bit = tapes.questBit(static_cast<QuestBit>(13));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickShelf(game, 12));
    pParty->_questBits.set(static_cast<QuestBit>(13)); // Quest progress fixture.
    ASSERT_NO_FATAL_FAILURE(clickShelf(game, 12));
    EXPECT_EQ(bit, tape(false, true));
    EXPECT_EQ(door, tape(DOOR_CLOSED, DOOR_OPENING));
    EXPECT_EQ(speech.flatten(), tape(SPEECH_DOOR_LOCKED));
}

GAME_TEST(MM8NativeBookshelves, D16ShelfOpensItsDoorWithoutAPrerequisite) {
    // d16's shelf 11 opens door 1 for any party that clicks it.
    ASSERT_NO_FATAL_FAILURE(beginNativeShelves(game));
    enterShelfMap(game, "d16.blv");
    auto door = tapes.doorState(1);
    auto speech = tapes.speeches();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickShelf(game, 11));
    EXPECT_EQ(door, tape(DOOR_CLOSED, DOOR_OPENING));
    EXPECT_EQ(speech.flatten().size(), 0);
}

GAME_TEST(MM8NativeBookshelves, AllNineFacesOfAD09ShelfShareOneUse) {
    // d09's shelf 452 spans nine faces that keep one map variable. Once a book has emptied it through one face,
    // another face of the same shelf draws nothing and gives nothing.
    ASSERT_NO_FATAL_FAILURE(beginNativeShelves(game));
    enterShelfMap(game, "d09.blv");
    auto used = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[52]); });
    auto books = tapes.totalItemCount(static_cast<ItemId>(401));
    test.startTaping();
    game.tick();
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, the tail that empties the shelf.
        ASSERT_NO_FATAL_FAILURE(clickShelf(game, 452));
        EXPECT_TRUE(random.consumed());
    }
    {
        bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
        ASSERT_NO_FATAL_FAILURE(clickShelf(game, 452, 1));
        EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
    }
    EXPECT_EQ(used, tape(0, 1));
    EXPECT_EQ(books, tape(0, 1));
}

GAME_TEST(MM8NativeBookshelves, LibraryShelfCountSurvivesTheDoorAndOnlyARefillRestocksIt) {
    // An Uplifted Library shelf gives three scrolls. The count it keeps has to survive leaving the library through its
    // door and coming back the same day, so the fourth click finds it empty. Only a refill of the library restocks it.
    ASSERT_NO_FATAL_FAILURE(beginNativeShelves(game));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId library = pMapTable->GetMapInfo("d40.blv");
    ASSERT_GT(pMapTable->pInfos[library].respawnIntervalDays, 0);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, library)); // The library door on Dagger Wound.
    const std::string empty = statusTexts(EVT_SOURCE_MAP, 451).at(0);
    auto count = tapes.custom([=] {
        return engine->_currentLoadedMapId == library ? std::optional(static_cast<int>(engine->_persistentVariables.mapVars[39])) : std::nullopt;
    });
    auto scrolls = tapes.totalItemCount(ITEM_TYPE_SPELL_SCROLL);
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    takeLibraryScroll(game, 451);
    takeLibraryScroll(game, 451);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island)); // The library's exit.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, library));
    takeLibraryScroll(game, 451);
    {
        bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
        ASSERT_NO_FATAL_FAILURE(clickShelf(game, 451));
        EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
    }
    {
        ScopedRollback refill(&pMapTable->pInfos[library].respawnIntervalDays, 0u); // The library refills on the next visit.
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, library));
    }
    takeLibraryScroll(game, 451);
    const int first = scrolls.front();
    EXPECT_EQ(count, tape<std::optional<int>>(0, 1, 2, std::nullopt, 2, 3, 4, std::nullopt, 0, 1));
    EXPECT_EQ(scrolls, tape(first, first + 1, first + 2, first + 3, first + 4));
    EXPECT_CONTAINS(status, empty);
}
