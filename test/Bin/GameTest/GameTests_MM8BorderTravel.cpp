#include <array>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <string>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/mm7_data.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/ItemGrid.h"
#include "Media/Audio/AudioPlayer.h"
#include "Utility/ScopeGuard.h"

static constexpr std::array<Pointi, 4> outsideBorders = {{{0, 22529}, {0, -22529}, {22529, 0}, {-22529, 0}}};

static void createBorderParty(EngineController &game) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection during border/arrival placement.
}

/** Dry, nearly level edge placement is a fixture. The party then crosses with ordinary forward input. */
static void openBorder(EngineController &game, MapId map, int direction) {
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

static void finishBorder(EngineController &game, MapId destination, int arrival) {
    for (int frame = 0; frame < 100; ++frame) {
        if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && !pParty->isAirborne())
            return;
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
    }
    throw Exception("Border travel did not settle at {}: current {}, screen {}, start {}", pMapTable->pInfos[destination].fileName,
        pMapTable->pInfos[engine->_currentLoadedMapId].fileName, int(current_screen_type), arrival);
}

static void expectNativeBorderArrival(const mm8::BorderRoute &route) {
    const auto type = pDecorationTable->decorationId(toString(static_cast<MapStartPoint>(route.arrival)));
    const auto point = std::ranges::find(pLevelDecorations, type, &LevelDecoration::uDecorationDescID);
    if (point == pLevelDecorations.end()) {
        // The party lands 512 units inside the named edge, facing into the map.
        const std::array<float, 4> inside = {pParty->pos.y, -pParty->pos.y, pParty->pos.x, -pParty->pos.x};
        EXPECT_EQ(inside[route.arrival - 1], mm8::kBorderAxisLimit - 512);
        constexpr std::array<int, 4> inward = {1536, 512, 1024, 0};
        EXPECT_EQ(pParty->_viewYaw, inward[route.arrival - 1]);
        EXPECT_EQ(pParty->_viewPitch, 0);
        return;
    }
    const Vec3f position = point->vPosition;
    EXPECT_EQ(pParty->pos.xy(), position.xy());
    bool water = false;
    int face = -1;
    const float height = ODM_GetFloorLevel(position, &water, &face);
    const float expectedZ = std::max(position.z, float(int(height) + 1));
    EXPECT_EQ(pParty->pos.z, expectedZ);
    EXPECT_EQ(pParty->uFallStartZ, expectedZ);
    EXPECT_EQ(pParty->_viewYaw, point->_yawAngle);
    EXPECT_EQ(pParty->_viewPitch, 0);
}

GAME_TEST(MM8BorderTravel, EveryNativeBorderUsesItsOwnDestinationAndDays) {
    createBorderParty(game);
    int connected = 0;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        game.teleportTo(map, Vec3f(0, 0, 1000), 0);
        game.goToGame();
        for (int direction = 0; direction < 4; ++direction) {
            SCOPED_TRACE(fmt::format("{} direction {}", file, direction));
            const auto position = outsideBorders[direction];
            const auto *route = mm8::borderRoute(mm8::travelRules(), file, position.x, position.y);
            const auto destination = pOutdoor->getTravelDestination(position.x, position.y);
            if (!route) {
                EXPECT_EQ(destination.map(), MAP_INVALID);
                continue;
            }
            ++connected;
            EXPECT_EQ(destination.map(), pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route->map)));
            EXPECT_EQ(uDefaultTravelTime_ByFoot, route->travelDays);
        }
    }
    EXPECT_EQ(connected, 28);
}

GAME_TEST(MM8BorderTravel, NativeTimeClampsWithoutMm7HirelingBranches) {
    const auto &exe = mm8::executable();
    EXPECT_EQ(exe.u8(0x442BE0), 0xA1);
    EXPECT_EQ(exe.u8(0x442BED), 0xC3);
    EXPECT_EQ(exe.u8(0x48A5C7), 0x0F);
    EXPECT_EQ(exe.u32(0x48A5CA) + 5, 0x4FE960u);
    EXPECT_EQ(exe.u32(0x48A5DB) + 5, 0x4FE994u);
    EXPECT_EQ(exe.u32(0x48A5F6) + 5, 0x4FE9C8u);
    EXPECT_EQ(exe.i16(0x43108F), 0x1D89);
    EXPECT_EQ(exe.u32(0x431091), 0xB21484u);
    EXPECT_EQ(exe.i16(0x431095), 0x1D89);
    EXPECT_EQ(exe.u32(0x431097), 0xB21480u);
    createBorderParty(game);
    pNPCStats->pNPCData[0].flags |= NPC_HIRED;
    pNPCStats->pNPCData[0].profession = NPC_PROFESSION_PATHFINDER; // Registration fixture must not alter MM8 time.
    uDefaultTravelTime_ByFoot = 5;
    EXPECT_EQ(getTravelTime(), 5);
    uDefaultTravelTime_ByFoot = 0;
    EXPECT_EQ(getTravelTime(), 1);
}

GAME_TEST(MM8BorderTravel, NativeMarkerUsesFirstMatchAuthoredHeightAndClearedMissingOutdoorStart) {
    createBorderParty(game);
    const auto map = pMapTable->GetMapInfo("out04.odm");
    game.teleportTo(map, Vec3f(0, 0, 1000), 0);
    {
        const auto type = pDecorationTable->decorationId(toString(MAP_START_POINT_SOUTH));
        const auto found = std::ranges::find(pLevelDecorations, type, &LevelDecoration::uDecorationDescID);
        ASSERT_NE(found, pLevelDecorations.end());
        const auto first = *found;
        auto duplicate = first; // Explicit duplicate-marker fixture isolates the native first-match rule.
        duplicate.vPosition = Vec3f(123, 456, 789);
        duplicate._yawAngle = 123;
        pLevelDecorations.push_back(duplicate);
        MM_AT_SCOPE_EXIT(pLevelDecorations.pop_back());
        const auto placement = MapDestination(map, MAP_START_POINT_SOUTH).resolvePlacement();
        ASSERT_TRUE(placement);
        EXPECT_EQ(placement->pos, first.vPosition);
        EXPECT_EQ(placement->yaw, first._yawAngle);
    }
    game.teleportTo(pMapTable->GetMapInfo("out03.odm"), Vec3f(0, 0, 1000), 0);
    const auto missing = pDecorationTable->decorationId(toString(MAP_START_POINT_NORTH));
    ASSERT_EQ(std::ranges::count(pLevelDecorations, missing, &LevelDecoration::uDecorationDescID), 0);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8MarkerlessBorderArrival.setValue(fixed);
        const auto fallback = MapDestination(engine->_currentLoadedMapId, MAP_START_POINT_NORTH).resolvePlacement();
        ASSERT_TRUE(fallback);
        EXPECT_EQ(fallback->pos.xy(), fixed ? Vec2f(-2560, 22016) : Vec2f(0, 0));
        EXPECT_EQ(fallback->pos.z, fixed ? pOutdoor->pTerrain.heightByPos(fallback->pos) : 0);
        EXPECT_EQ(fallback->yaw, fixed ? 1536 : 0);
        EXPECT_EQ(fallback->pitch, 0);
    }
}

GAME_TEST(MM8BorderTravel, WalkAllDefinedBordersCancelThenConfirmAndArriveAtNativeStartPoint) {
    createBorderParty(game);
    int completed = 0;
    for (int map = 1; map <= mm8::kBorderMapCount; ++map) {
        for (int direction = 0; direction < 4; ++direction) {
            const auto &route = mm8::travelRules().borders[map - 1][direction];
            if (!route.map)
                continue;
            SCOPED_TRACE(fmt::format("out{:02}.odm direction {}", map, direction));
            const auto source = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", map));
            openBorder(game, source, direction);
            pParty->SetFood(route.travelDays);
            const auto before = pParty->GetPlayingTime();
            const int gold = pParty->GetGold();
            EXPECT_EQ(pBtn_YES->rect.topLeft(), Pointi(516, 391));
            EXPECT_EQ(pBtn_ExitCancel->rect.topLeft(), Pointi(516, 431));
            EXPECT_EQ(pBtn_YES->vTextures.size(), 3);
            EXPECT_EQ(pBtn_ExitCancel->vTextures.size(), 3);
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 445}); // Native art, independent of the registered rectangle.
            game.tick();
            EXPECT_EQ(current_screen_type, SCREEN_GAME);
            EXPECT_EQ(engine->_currentLoadedMapId, source);
            EXPECT_EQ(pParty->GetPlayingTime(), before);
            EXPECT_EQ(pParty->GetFood(), route.travelDays);
            openBorder(game, source, direction);
            for (auto &member : pParty->pCharacters) {
                member.health = 1;
                member.mana = 0;
            }
            const auto departure = pParty->GetPlayingTime();
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
            const auto destination = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
            finishBorder(game, destination, route.arrival);
            EXPECT_EQ(pParty->GetFood(), 0);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_GE(pParty->GetPlayingTime() - departure, Duration::fromDays(route.travelDays));
            EXPECT_LT(pParty->GetPlayingTime() - departure, Duration::fromDays(route.travelDays) + Duration::fromMinutes(1));
            for (const auto &member : pParty->pCharacters) {
                EXPECT_EQ(member.health, member.GetMaxHealth());
                EXPECT_EQ(member.mana, member.GetMaxMana());
                EXPECT_FALSE(member.conditions.has(CONDITION_WEAK));
            }
            expectNativeBorderArrival(route);
            settleOnArrivalFloor(game);
            expectStandingOnFloor();
            ++completed;
        }
    }
    EXPECT_EQ(completed, 28);
}

GAME_TEST(MM8BorderTravel, WalkingFromRavenshoreIntoAlvarPlaysAlvarsTrack) {
    // Walking over Ravenshore's border into Alvar plays the track Alvar names once the days on the road have passed.
    constexpr MusicId ravenshoreTrack = MusicId(9); // Mapstats' Redbook Track column.
    constexpr MusicId alvarTrack = MusicId(3);
    createBorderParty(game);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId alvar = pMapTable->GetMapInfo("out03.odm");
    const auto &route = mm8::travelRules().borders[1][0];
    ASSERT_EQ(route.map, 3);
    ASSERT_EQ(route.travelDays, 5);
    openBorder(game, ravenshore, 0);
    auto maps = tapes.map();
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto days = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
    finishBorder(game, alvar, route.arrival);
    test.stopTaping();
    EXPECT_EQ(maps, tape(ravenshore, alvar));
    EXPECT_EQ(requests.flatten(), tape(alvarTrack));
    EXPECT_EQ(playing, tape(ravenshoreTrack, alvarTrack));
    ASSERT_EQ(days.size(), 2);
    EXPECT_EQ(days[1], days[0] + 5);
}

GAME_TEST(MM8BorderTravel, ReturningToRavenshoreBeforeTheLastLordDoesNotPlayTheEnding) {
    // The party can return to Ravenshore and keep playing before the last lord is freed.
    createBorderParty(game);
    const MapId alvar = pMapTable->GetMapInfo("out03.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const auto &borders = mm8::travelRules().borders[2];
    const auto route = std::ranges::find(borders, 2, &mm8::BorderRoute::map);
    ASSERT_NE(route, borders.end());
    openBorder(game, alvar, route - borders.begin());
    pParty->SetFood(route->travelDays);
    auto maps = tapes.map();
    auto screens = tapes.screen();
    auto rescued = tapes.questBit(static_cast<QuestBit>(56));
    auto completed = tapes.questBit(static_cast<QuestBit>(228));
    auto experience = tapes.totalExperience();
    test.startTaping();
    game.tick();
    game.pressGuiButton("Transition_Yes");
    finishBorder(game, ravenshore, route->arrival);
    test.stopTaping();

    EXPECT_EQ(maps, tape(alvar, ravenshore));
    EXPECT_MISSES(screens, SCREEN_GAMEOVER_WINDOW);
    EXPECT_EQ(screens.back(), SCREEN_GAME);
    EXPECT_EQ(rescued, tape(false));
    EXPECT_EQ(completed, tape(false));
    EXPECT_EQ(experience.delta(), 0);
}

GAME_TEST(MM8BorderTravel, ReturningToRavenshoreAfterTheLastLordPlaysTheEndingMovie) {
    // Confirming the trip to Ravenshore after the final rescue plays the ending movie before the certificate.
    createBorderParty(game);
    const MapId alvar = pMapTable->GetMapInfo("out03.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const auto &borders = mm8::travelRules().borders[2];
    const auto route = std::ranges::find(borders, 2, &mm8::BorderRoute::map);
    ASSERT_NE(route, borders.end());
    openBorder(game, alvar, route - borders.begin());
    pParty->SetFood(route->travelDays);
    pParty->_questBits.set(static_cast<QuestBit>(56)); // The last lord has been freed.
    engine->config->debug.NoVideo.setValue(false);

    auto maps = tapes.map();
    auto requests = tapes.videoRequests();
    auto scene = tapes.custom([] { return std::tuple(current_screen_type, pMediaPlayer->IsMoviePlaying(), gameTimer->isPaused()); });
    test.startTaping();
    game.tick();
    game.pressGuiButton("Transition_Yes");
    for (int frame = 0; frame < 100 && current_screen_type != SCREEN_VIDEO && current_screen_type != SCREEN_GAMEOVER_WINDOW; ++frame)
        game.tick(); // Cross the border and load Ravenshore before its arrival event presents the ending.

    EXPECT_EQ(scene.back(), std::tuple(SCREEN_VIDEO, true, true));
    if (current_screen_type == SCREEN_VIDEO) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    EXPECT_EQ(scene.back(), std::tuple(SCREEN_GAMEOVER_WINDOW, false, true));
    EXPECT_EQ(maps, tape(alvar, ravenshore));
    EXPECT_EQ(requests.flatten(), tape<std::string>("wingame"));
    test.stopTaping();
    game.goToGame();
}

GAME_TEST(MM8BorderTravel, DISABLED_BorderOfferAndArrivalCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BORDER_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    createBorderParty(game);
    const auto &route = mm8::travelRules().borders[1][2];
    const auto capture = [&](const char *suffix) {
        const auto path = fmt::format("{}-{}.png", stem, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    openBorder(game, pMapTable->GetMapInfo("out02.odm"), 2);
    pParty->SetFood(route.travelDays);
    game.moveMouse({400, 300});
    game.tick();
    capture("offer");
    game.moveMouse({550, 405});
    game.tick();
    capture("confirm-hover");
    game.moveMouse({550, 445});
    game.tick();
    capture("cancel-hover");
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    capture("cancelled");
    openBorder(game, pMapTable->GetMapInfo("out02.odm"), 2);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishBorder(game, pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map)), route.arrival);
    expectNativeBorderArrival(route);
    capture("arrived");
}

GAME_TEST(MM8BorderTravel, NoFoodAndShortFoodKeepNativeHealingWeaknessAndConsumption) {
    createBorderParty(game);
    const auto &route = mm8::travelRules().borders[1][2];
    ASSERT_EQ(route.travelDays, 5);
    for (int rations : {0, 4, 5}) {
        SCOPED_TRACE(rations);
        openBorder(game, pMapTable->GetMapInfo("out02.odm"), 2);
        restAndHeal(0_ticks); // Explicit clean-condition fixture before each food branch.
        pParty->SetFood(rations);
        pParty->SetGold(200);
        pParty->days_played_without_rest = 0;
        std::array<int, 2> health, mana;
        for (size_t i = 0; i < 2; ++i) {
            auto &member = pParty->pCharacters[i];
            health[i] = member.GetMaxHealth();
            mana[i] = member.GetMaxMana();
            member.health = 1;
            member.mana = 0;
        }
        game.pressGuiButton("Transition_Yes");
        finishBorder(game, pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map)), route.arrival);
        EXPECT_EQ(pParty->GetFood(), std::max(0, rations - route.travelDays));
        EXPECT_EQ(pParty->GetGold(), 200);
        EXPECT_EQ(pParty->days_played_without_rest, rations < route.travelDays ? 1 : 0);
        for (size_t i = 0; i < 2; ++i) {
            const auto &member = pParty->pCharacters[i];
            EXPECT_EQ(member.health, health[i]); // Original rest/heal precedes the shortage's Weak condition.
            EXPECT_EQ(member.mana, mana[i]);
            EXPECT_EQ(member.conditions.has(CONDITION_WEAK), rations < route.travelDays);
        }
    }
}

GAME_TEST(MM8BorderTravel, DroppedItemStaysOnItsOwnMapAcrossABorder) {
    // An item dropped on one map stays there when the party walks across a border and back, and never shows up on the other map.
    createBorderParty(game);
    constexpr int source = 2; // Ravenshore.
    constexpr int direction = 2; // East.
    const auto &route = mm8::travelRules().borders[source - 1][direction];
    ASSERT_GT(route.map, 0);
    ASSERT_LE(route.map, mm8::kBorderMapCount);
    const auto &back = mm8::travelRules().borders[route.map - 1][direction ^ 1];
    ASSERT_EQ(back.map, source);
    const MapId home = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", source));
    const MapId away = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
    constexpr ItemId item = static_cast<ItemId>(529); // A dagger the hero carries in the backpack.
    const auto carried = mm8::addItemById(&pParty->pCharacters[0].inventory, item, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    const Pointi cell = mapFromInventoryGrid(carried.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
    auto ground = tapes.custom([item] {
        const auto count = std::ranges::count_if(pSpriteObjects, [item](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.containing_item.itemId == item && (sprite.uAttributes & SPRITE_DROPPED_BY_PLAYER);
        });
        return fmt::format("{} {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, count);
    });
    openBorder(game, home, direction); // Stands the party on the home map, next to the border.
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445}); // Native cancel art.
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.teleportTo(home, pParty->pos, 180); // Faces back into the map, so the thrown item lands on it.
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, {320, 40}); // A click on the sky throws the held item to the ground.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    openBorder(game, home, direction);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
    finishBorder(game, away, route.arrival);
    openBorder(game, away, direction ^ 1);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishBorder(game, home, back.arrival);
    test.stopTaping();
    const std::string homeName = pMapTable->pInfos[home].fileName;
    const std::string awayName = pMapTable->pInfos[away].fileName;
    EXPECT_CONTAINS(ground, awayName + " 0");
    EXPECT_MISSES(ground, awayName + " 1");
    EXPECT_EQ(ground.back(), homeName + " 1");
}

GAME_TEST(MM8BorderTravel, FailedDestinationLoadKeepsTheDeparture) {
    // The game quit when the map across a border failed to load.
    createBorderParty(game);
    constexpr int direction = 2; // East.
    const auto &route = mm8::travelRules().borders[1][direction];
    const MapId home = pMapTable->GetMapInfo("out02.odm");
    const MapId away = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
    constexpr ItemId item = static_cast<ItemId>(529); // A dagger the hero carries in the backpack.
    const auto carried = mm8::addItemById(&pParty->pCharacters[0].inventory, item, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    const Pointi cell = mapFromInventoryGrid(carried.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
    openBorder(game, home, direction);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445}); // Native cancel art.
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.teleportTo(home, pParty->pos, 180); // Faces back into the map, so the thrown item lands on it.
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseButton(BUTTON_LEFT, {320, 40}); // A click on the sky throws the held item to the ground.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    openBorder(game, home, direction);
    pParty->SetFood(route.travelDays);
    pParty->SetGold(200);

    auto mapTape = tapes.map();
    auto posTape = tapes.custom([] { return pParty->pos.xy(); }); // The reloaded map settles the party onto its ground.
    auto goldTape = tapes.gold();
    auto foodTape = tapes.food();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    auto groundTape = tapes.custom([item] {
        return static_cast<int>(std::ranges::count_if(pSpriteObjects, [item](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.containing_item.itemId == item && (sprite.uAttributes & SPRITE_DROPPED_BY_PLAYER);
        }));
    });
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    test.startTaping();
    game.tick(); // Records the departure. The open border offer keeps the clock stopped.
    mm8::testing::setDestinationLoadFailureForTest(away);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
    game.skipLoadingScreen(); // The destination's loading screen runs into the departure's.

    EXPECT_EQ(mapTape, tape(home, away, home));
    EXPECT_EQ(posTape, tape(posTape.front()));
    EXPECT_EQ(goldTape, tape(200));
    EXPECT_EQ(foodTape, tape(route.travelDays, 0, route.travelDays));
    EXPECT_EQ(dayTape, tape(dayTape.front(), dayTape.front() + route.travelDays, dayTape.front()));
    EXPECT_EQ(groundTape, tape(1, 0, 1));
    EXPECT_CONTAINS(statusTape, "The destination could not be loaded.");
    EXPECT_EQ(screenTape.back(), SCREEN_CHANGE_LOCATION); // The departure stands past the edge, so the border is offered again.
}

GAME_TEST(MM8BorderTravel, DISABLED_WriteBorderDepartureProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    createBorderParty(game);
    const auto &route = mm8::travelRules().borders[1][2];
    openBorder(game, pMapTable->GetMapInfo("out02.odm"), 2);
    pParty->SetFood(route.travelDays);
    pParty->SetGold(200);
    pParty->velocity.x = 17; // Explicit native continuation fixture: confirmation clears horizontal motion before saving.
    pParty->velocity.y = -9;
    for (auto &member : pParty->pCharacters) {
        member.health = 1;
        member.mana = 0;
        ASSERT_TRUE(mm8::applyPersonalBuff(&member.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM],
            pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 7));
    }
    game.pressGuiButton("Transition_Yes");
    finishBorder(game, pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map)), route.arrival);
    EXPECT_EQ(pParty->GetFood(), 0);
    EXPECT_EQ(pParty->GetGold(), 200);
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(saved);
    EXPECT_FALSE(saved->fromBackup);
    EXPECT_EQ(saved->session->header().mapName(), "out02.odm");
    const auto &departure = saved->session->party();
    EXPECT_EQ(departure.GetFood(), route.travelDays);
    EXPECT_EQ(departure.GetGold(), 200);
    EXPECT_EQ(departure.pCharacters.size(), 2);
    EXPECT_EQ(departure.pCharacters[0].health, 1);
    EXPECT_TRUE(departure.pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    EXPECT_GT(departure.pos.x, mm8::kBorderAxisLimit);
    EXPECT_EQ(departure.velocity.xy(), Vec2f(0, 0));
    saveClassProfile(game, true); // Ordinary arrival checkpoint satisfies the existing exact-profile reader guard.
}

GAME_TEST(MM8BorderTravel, DISABLED_ReadBorderDepartureProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, std::string("autosave.mm8"), &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    const auto origin = pMapTable->GetMapInfo("out02.odm");
    for (int frame = 0; frame < 120; ++frame) {
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == origin && current_screen_type == SCREEN_CHANGE_LOCATION)
            break;
    }
    ASSERT_EQ(engine->_currentLoadedMapId, origin);
    ASSERT_EQ(current_screen_type, SCREEN_CHANGE_LOCATION); // Native departure coordinates offer the border again.
    EXPECT_EQ(pParty->GetFood(), 5);
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_EQ(pParty->pCharacters.size(), 2);
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
    EXPECT_TRUE(pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    EXPECT_EQ(pParty->velocity.xy(), Vec2f(0, 0));
    game.pressGuiButton("Transition_No");
    game.tick(30);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_currentLoadedMapId, origin);
    EXPECT_EQ(pParty->GetFood(), 5);
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
}

GAME_TEST(MM8BorderRollbackProfile, DISABLED_WriteProfile) {
    // A save made after a failed border trip loads in a new process. This process fails the trip and saves.
    ASSERT_TRUE(mm8::startupSessionProfile());
    createBorderParty(game);
    constexpr int direction = 2; // East.
    const auto &route = mm8::travelRules().borders[1][direction];
    const MapId home = pMapTable->GetMapInfo("out02.odm");
    const MapId away = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
    openBorder(game, home, direction);
    pParty->SetFood(route.travelDays);
    pParty->SetGold(200);
    auto mapTape = tapes.map();
    auto foodTape = tapes.food();
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    test.startTaping();
    game.tick(); // Records the departure. The open border offer keeps the clock stopped.
    mm8::testing::setDestinationLoadFailureForTest(away);
    MM_AT_SCOPE_EXIT(mm8::testing::setDestinationLoadFailureForTest(MAP_INVALID));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
    game.skipLoadingScreen(); // The destination's loading screen runs into the departure's.
    ASSERT_EQ(current_screen_type, SCREEN_CHANGE_LOCATION); // The departure stands past the edge, so the border is offered again.
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445}); // Native cancel art.
    game.tick();
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(home, away, home));
    EXPECT_EQ(foodTape, tape(route.travelDays, 0, route.travelDays));
    EXPECT_CONTAINS(statusTape, "The destination could not be loaded.");
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    game.pressKey(PlatformKey::KEY_DOWN);
    for (int frame = 0; frame < 16 && pParty->pos.x > mm8::kBorderAxisLimit - 256; ++frame)
        game.tick(); // The party backs away from the edge, so a load doesn't offer the border again.
    game.releaseKey(PlatformKey::KEY_DOWN);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_LT(pParty->pos.x, mm8::kBorderAxisLimit);
    saveClassProfile(game, true);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto departure = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", resources);
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    ASSERT_TRUE(departure);
    ASSERT_TRUE(saved);
    EXPECT_EQ(departure->session->header().mapName(), "out02.odm");
    EXPECT_EQ(saved->session->header().mapName(), "out02.odm");
    EXPECT_EQ(departure->session->party().GetFood(), route.travelDays);
    EXPECT_EQ(saved->session->party().GetFood(), route.travelDays);
    EXPECT_EQ(saved->session->party().GetGold(), 200);
}

GAME_TEST(MM8BorderRollbackProfile, DISABLED_VerifyProfile) {
    // The save made after a failed border trip loads in a new process, and the same trip then arrives.
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    constexpr int direction = 2; // East.
    const auto &route = mm8::travelRules().borders[1][direction];
    const MapId home = pMapTable->GetMapInfo("out02.odm");
    const MapId away = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
    loadClassProfile(game, "save000.mm8");
    auto mapTape = tapes.map();
    auto foodTape = tapes.food();
    auto goldTape = tapes.gold();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    test.startTaping();
    game.tick(); // Record the loaded party before the input changes it.
    openBorder(game, home, direction);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
    finishBorder(game, away, route.arrival);
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(home, away));
    EXPECT_EQ(foodTape, tape(route.travelDays, 0));
    EXPECT_EQ(goldTape, tape(200));
    EXPECT_EQ(dayTape.delta(), route.travelDays);
}
