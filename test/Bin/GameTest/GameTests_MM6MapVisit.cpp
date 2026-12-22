#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"
#include "Io/Mouse.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

static constexpr std::array<std::string_view, 16> mm6Skies = {
    "sky01", "sky02", "sky03", "sky05", "sky06", "sky07", "sky08", "sky09", "sky10", "sky12", "sky13", "sky14", "sky15", "sky16", "sky18", "sky19"};

static std::filesystem::path ownerOnlyProfile() {
    const char *value = std::getenv("ENROTH_MM6_RESTART_PROFILE");
    if (!value || !*value)
        return {};
    const std::filesystem::path root = std::filesystem::canonical(std::filesystem::path(value));
    if (root.parent_path() != std::filesystem::canonical(std::filesystem::temp_directory_path()) ||
        !root.filename().string().starts_with("mm6-restart-") ||
        (std::filesystem::status(root).permissions() &
         (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) != std::filesystem::perms::none)
        throw std::runtime_error("MM6 visit test needs an owner-only system-temp profile");
    return root;
}

static bool enabled(std::string_view value) {
    const char *flag = std::getenv("ENROTH_MM6_VISIT_ENABLE");
    return flag && std::string_view(flag) == value;
}

static std::string fileText(const std::filesystem::path &path) {
    std::ifstream input(path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static void confirmTransition(EngineController &game) {
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
}

static void walkOverEdge(EngineController &game, MapId map, Vec3f pos, int yaw) {
    game.teleportTo(map, pos, yaw); // Next to the edge, facing it.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(2); // The party walks off the edge and the travel dialogue opens.
    game.releaseKey(PlatformKey::KEY_UP);
    confirmTransition(game);
}

static void toOutd3AndBack(EngineController &game) {
    // Five days of travel each way.
    walkOverEdge(game, pMapTable->GetMapInfo("oute3.odm"), Vec3f(-22450, -10000, 100), 180); // The west edge.
    walkOverEdge(game, pMapTable->GetMapInfo("outd3.odm"), Vec3f(22450, -10000, 164), 0); // The east edge.
}

static void enterD02(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-21456, -286, 193), 90); // In front of the d02 door, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
}

static void leaveD02(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(16384, -19626, 864.5f), 270); // In front of the way out, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
}

static void toD02AndBack(EngineController &game) {
    enterD02(game);
    leaveD02(game);
}

static void waitHours(EngineController &game, int hours) {
    // Waits in the rest screen an hour at a time, then closes it.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    for (int hour = 0; hour < hours; hour++) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick(); // The hour passes.
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-visit-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveAndLoadFromMenu(EngineController &game) {
    // Saves into a new slot from the Escape menu, then loads that slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    const auto &slots = saveLoadMenu()->slots();
    const auto slot = std::ranges::find(slots, std::string("save000.ec6"), &SavegameSlot::fileName);
    ASSERT_NE(slot, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

static std::string outdoorSky() {
    return uCurrentlyLoadedLevelType == LEVEL_OUTDOOR ? pOutdoor->weather.skyTextureName : std::string();
}

static Time loadedMapLastVisit() {
    return uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;
}

static void faceFountain(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-10028, -7168, 0), 0); // West of the Sorpigal fountain, facing it.
    game.pointMouseAtFace(863); // Its water, at the feet of the statue in the middle.
    game.moveMouse(mouse->position() + Pointi(0, 20)); // Onto the near water, the statue's sprite covers its feet on some frames.
    game.tick();
}

static void drinkFromFountain(EngineController &game) {
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

GAME_TEST(MM6MapVisit, LaterDayReturnRollsTheSky) {
    // An MM6 map never recorded the party leaving it, so a return days later was a first visit again, under sky01.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    auto mapTape = tapes.map();
    auto timeTape = tapes.time();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    auto visitTape = tapes.custom([] { return loadedMapLastVisit(); });
    test.startTaping();

    toOutd3AndBack(game);

    EXPECT_EQ(mapTape, tape(oute3, outd3, oute3));
    EXPECT_EQ(skyTape, tape("sky01", "", "sky01", "", "sky19")); // Both first visits are sky01, the loading screens have no sky.
    EXPECT_TRUE(std::ranges::contains(mm6Skies, skyTape.back()));
    ASSERT_EQ(visitTape.size(), 2);
    EXPECT_EQ(visitTape[0], Time());
    EXPECT_CONTAINS(timeTape, visitTape[1]); // The party left at the edge, before the trip.
    EXPECT_CONTAINS(timeTape, visitTape[1] + Duration::fromDays(5));
}

GAME_TEST(MM6MapVisit, SameDayReturnKeepsTheSky) {
    // An MM6 map never recorded the party leaving it, so a return on the same day was a first visit again, under sky01
    // instead of the sky the party left.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    toOutd3AndBack(game);
    auto mapTape = tapes.map();
    auto timeTape = tapes.time();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    auto visitTape = tapes.custom([] { return loadedMapLastVisit(); });
    test.startTaping();

    toD02AndBack(game);

    EXPECT_EQ(mapTape, tape(oute3, d02, oute3));
    ASSERT_EQ(skyTape.size(), 3);
    EXPECT_NE(skyTape[0], "sky01"); // Rolled on the return from outd3.
    EXPECT_EQ(skyTape[1], "");
    EXPECT_EQ(skyTape[2], skyTape[0]);
    EXPECT_EQ(timeTape.back().toDays(), timeTape.front().toDays());
    ASSERT_GE(visitTape.size(), 2);
    EXPECT_CONTAINS(timeTape, visitTape.back()); // Left at the d02 door.
    EXPECT_GT(visitTape.back(), visitTape.front());
}

GAME_TEST(MM6MapVisit, SameDayReturnToARefilledMapKeepsTheSky) {
    // A timed MM6 refill took the map's visit block from the shipped delta, so a same-day return to a map that refilled
    // was a first visit again, under sky01 instead of the sky the party left.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    toOutd3AndBack(game);
    ScopedRollback refill(&pMapTable->pInfos[oute3].respawnIntervalDays, 0u); // New Sorpigal refills on every return.
    auto mapTape = tapes.map();
    auto timeTape = tapes.time();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    auto visitTape = tapes.custom([] { return loadedMapLastVisit(); });
    auto respawnTape = tapes.custom([=] {
        return engine->_currentLoadedMapId == oute3 ? std::optional(pOutdoor->ddm.respawnCount) : std::nullopt;
    });
    test.startTaping();

    toD02AndBack(game);

    EXPECT_EQ(mapTape, tape(oute3, d02, oute3));
    ASSERT_EQ(respawnTape.size(), 3);
    ASSERT_TRUE(respawnTape.front() && respawnTape.back());
    EXPECT_EQ(*respawnTape.back(), *respawnTape.front() + 1);
    ASSERT_EQ(skyTape.size(), 3);
    EXPECT_NE(skyTape[0], "sky01"); // Rolled on the return from outd3.
    EXPECT_EQ(skyTape[1], "");
    EXPECT_EQ(skyTape[2], skyTape[0]);
    EXPECT_EQ(timeTape.back().toDays(), timeTape.front().toDays());
    ASSERT_GE(visitTape.size(), 2);
    EXPECT_CONTAINS(timeTape, visitTape.back()); // Left at the d02 door.
    EXPECT_GT(visitTape.back(), visitTape.front());
}

GAME_TEST(MM6MapVisit, FountainRefillsADayAfterTheLastVisit) {
    // A drained MM6 fountain was full again whenever the party came back, its daily refill went off on every return as
    // if the map had never been visited. It refills on a return a day or more after the party left, not the same day,
    // and heals 30 times before it runs dry.
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const std::string healed = engine->_levelStrings[14]; // Hit points restored.
    const std::string empty = engine->_levelStrings[8]; // Refreshing, and nothing else.
    auto statusTape = tapes.statusBar();
    auto timeTape = tapes.time();
    test.startTaping();

    game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads, the fountain fills.
    faceFountain(game);
    for (int drink = 0; drink < 30; drink++)
        drinkFromFountain(game);
    ASSERT_EQ(statusTape.back(), healed);
    drinkFromFountain(game);
    ASSERT_EQ(statusTape.back(), empty);

    for (bool laterDay : {false, true}) {
        if (laterDay) {
            toOutd3AndBack(game);
        } else {
            toD02AndBack(game);
        }
        game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads.
        faceFountain(game);
        drinkFromFountain(game);
        EXPECT_EQ(statusTape.back(), laterDay ? healed : empty) << laterDay;
    }
    EXPECT_GE(timeTape.back() - timeTape.front(), Duration::fromDays(10));
}

GAME_TEST(MM6MapVisit, FountainRefillCountsDownWhileAway) {
    // An MM6 map started its timers over on every visit, so a drained fountain the party left wasn't full again on a
    // return after its refill time, it waited for the next midnight from the return. Its refill comes a day after the
    // last one, also across a save and a load while the party is away.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const std::string healed = engine->_levelStrings[14]; // Hit points restored.
    const std::string empty = engine->_levelStrings[8]; // Refreshing, and nothing else.
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    auto mapTape = tapes.map();
    auto statusTape = tapes.statusBar();
    auto timeTape = tapes.time();
    auto visitTape = tapes.custom([] { return loadedMapLastVisit(); });
    test.startTaping();

    game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads, the fountain fills.
    faceFountain(game);
    for (int drink = 0; drink < 30; drink++)
        drinkFromFountain(game);
    ASSERT_EQ(statusTape.back(), healed);
    drinkFromFountain(game);
    ASSERT_EQ(statusTape.back(), empty);
    waitHours(game, 14); // Up to the last hour before midnight, when the original refill would have come.
    enterD02(game);
    engine->config->debug.NoDamage.setValue(true); // The dungeon's monsters attack the party through the wait.
    game.tick(12000); // Ten hours, the dungeon's monsters refuse a rest.
    saveAndLoadFromMenu(game);
    leaveD02(game);
    game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads.
    faceFountain(game);
    drinkFromFountain(game);

    EXPECT_EQ(statusTape.back(), healed);
    EXPECT_EQ(mapTape.back(), oute3);
    EXPECT_CONTAINS(mapTape, d02);
    EXPECT_LT(timeTape.back() - visitTape.back(), Duration::fromDays(1)); // Back less than a day after leaving.
    EXPECT_GT(timeTape.back() - timeTape.front(), Duration::fromDays(1)); // More than a day after the fountain filled on arrival.
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6MapVisit, TimerWithoutIntervalWaitsForItsTimeOfDay) {
    // An MM6 OnTimer without an interval went off as soon as the party entered its map, so the Temple of the Sun ran
    // its night, dawn and sunset timers at once. Its dawn timer goes off first 88 hours after the midnight that began
    // the arrival day, the time of day the GrayFace patch counts from. It came back a day later, where the patch counts
    // 88 hours from the midnight of the day it went off, so it comes back every three days.
    startNewGameThroughInput(game);
    const MapId t4 = pMapTable->GetMapInfo("t4.blv");
    game.teleportTo(pMapTable->GetMapInfo("outd2.odm"), Vec3f(-7608, 4032, 96), 180); // In front of the temple door, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, t4);
    engine->config->debug.NoDamage.setValue(true); // The temple's monsters hunt the party through the four-day wait.
    const Time dawn = Time::fromDays(3) + Duration::fromHours(16);
    using TempleState = std::tuple<std::string, bool, bool>; // The window's sky, and whether each of the two lights is on.
    const TempleState night("sky_nit1", false, false);
    const TempleState lit("orair256", true, true);
    auto timeTape = tapes.time();
    auto templeTape = tapes.custom([] {
        GraphicsImage *sky = pIndoor->faces[79].GetTexture();
        return TempleState(sky ? sky->name() : std::string(), !(pIndoor->lights[0].uAtributes & 8), !(pIndoor->lights[1].uAtributes & 8));
    });
    test.startTaping();

    game.tick(94798); // Up to the last frame before 16:00 on the third day.
    EXPECT_LT(timeTape.back(), dawn);
    EXPECT_EQ(templeTape, tape(night));
    game.tick(2); // The event processor's next timer check runs the dawn timer.
    EXPECT_GE(timeTape.back(), dawn);
    EXPECT_EQ(templeTape, tape(night, lit));

    game.tick(30000); // Past 16:00 on the fourth day, the night timer has gone off at 21:00.
    EXPECT_EQ(templeTape, tape(night, lit, night));
    game.tick(56390); // Up to just before 16:00 on the sixth day.
    EXPECT_LT(timeTape.back(), dawn + Duration::fromDays(3));
    EXPECT_EQ(templeTape, tape(night, lit, night));
    game.tick(12); // A timer check runs the dawn timer.
    EXPECT_EQ(templeTape, tape(night, lit, night, lit));
}

GAME_TEST(MM6MapVisitHeadless, DISABLED_SaveInDungeonAfterSkyRoll) {
    // A save in a dungeon keeps the visit of the outdoor map the party came from, its time and its sky.
    if (!enabled("strict-visit-write"))
        GTEST_SKIP() << "Run only as the first visit child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    toOutd3AndBack(game);
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    test.startTaping();

    game.teleportTo(oute3, Vec3f(-21456, -286, 193), 90); // In front of the d02 door, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_V);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.

    EXPECT_EQ(mapTape, tape(oute3, d02));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
    ASSERT_EQ(skyTape.size(), 2);
    EXPECT_NE(skyTape[0], "sky01"); // Rolled on the return from outd3.
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    std::ofstream(profile / "expected-visit.txt") << skyTape[0] << "\n";
}

GAME_TEST(MM6MapVisitHeadless, DISABLED_LoadedSaveKeepsTheVisit) {
    // A fresh MM6 process loads the dungeon save, and the outdoor map the party walks back out to is a same-day return
    // under the sky it left, last visited when the door autosaved. The dungeon was last visited at the save.
    if (!enabled("strict-visit-reload"))
        GTEST_SKIP() << "Run only after the visit write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    std::istringstream expected(fileText(profile / "expected-visit.txt"));
    std::string savedSky;
    ASSERT_TRUE(std::getline(expected, savedSky));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    test.startTaping();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto timeTape = tapes.time();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    auto visitTape = tapes.custom([] { return engine->_currentLoadedMapId == MAP_INVALID ? Time() : loadedMapLastVisit(); });

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 2); // The autosave from the d02 door, then the dungeon slot.
    ASSERT_EQ(saveLoadMenu()->slots()[1].fileName, "save000.ec6");
    const Time doorTime = saveLoadMenu()->slots()[0].header.playingTime;
    const Time saveTime = saveLoadMenu()->slots()[1].header.playingTime;
    game.pressGuiButton("LoadMenu_Slot1");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(mapTape.back(), d02);
    game.teleportTo(d02, Vec3f(16384, -19626, 864.5f), 270); // In front of the way out, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);

    EXPECT_EQ(mapTape, tape(MAP_INVALID, d02, oute3));
    EXPECT_EQ(skyTape.back(), savedSky);
    ASSERT_GE(visitTape.size(), 3);
    EXPECT_EQ(visitTape[1], saveTime);
    EXPECT_EQ(visitTape.back(), doorTime);
    EXPECT_EQ(timeTape.back().toDays(), saveTime.toDays());
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6MapVisitHeadless, DISABLED_SaveOnFirstMapAfterDrainingTheFountain) {
    // A party that never left the first map drains the Sorpigal fountain and saves there.
    if (!enabled("strict-visit-first-map-write"))
        GTEST_SKIP() << "Run only as the first-map visit write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const std::string empty = engine->_levelStrings[8]; // Refreshing, and nothing else.
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto armedTape = tapes.custom([] { return mm6::isFirstMapManualSaveArmed(); });
    test.startTaping();

    game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads, the fountain fills.
    faceFountain(game);
    for (int drink = 0; drink < 31; drink++)
        drinkFromFountain(game);
    ASSERT_EQ(statusTape.back(), empty);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm")));
    EXPECT_EQ(armedTape, tape(true)); // Saved through the first-map session.
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6MapVisitHeadless, DISABLED_LoadedFirstMapSaveKeepsTheFountainDry) {
    // A first-map MM6 save didn't record the visit, so a fresh process loading it treated the first map as never
    // visited and refilled the drained fountain at once. The save time is the last visit, the fountain stays dry.
    if (!enabled("strict-visit-first-map-reload"))
        GTEST_SKIP() << "Run only after the first-map visit write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    test.startTaping();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto skyTape = tapes.custom([] { return outdoorSky(); });
    auto visitTape = tapes.custom([] { return engine->_currentLoadedMapId == MAP_INVALID ? Time() : loadedMapLastVisit(); });

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 2); // The autosave of the new party, then the drained-fountain slot.
    ASSERT_EQ(saveLoadMenu()->slots()[1].fileName, "save000.ec6");
    const Time saveTime = saveLoadMenu()->slots()[1].header.playingTime;
    game.pressGuiButton("LoadMenu_Slot1");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(mapTape.back(), oute3);
    const std::string empty = engine->_levelStrings[8]; // Refreshing, and nothing else.
    game.tick(10); // The event processor checks the map's timers 30 game seconds after the map loads.
    faceFountain(game);
    drinkFromFountain(game);

    EXPECT_EQ(mapTape, tape(MAP_INVALID, oute3));
    EXPECT_EQ(visitTape, tape(Time(), saveTime));
    EXPECT_EQ(skyTape.back(), "sky01");
    EXPECT_EQ(statusTape.back(), empty);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}
