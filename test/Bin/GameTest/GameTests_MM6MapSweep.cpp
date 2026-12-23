#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <glad/gl.h> // NOLINT: not a C system header.

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6MapVisit.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIBranchlessDialogue.h"

#include "Library/Color/ColorTable.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/ScopeGuard.h"

#include "MM6MapEntranceForTest.h"
#include "OffscreenCaptureForTest.h"
#include "WorldTextureStateForTest.h"

struct SweepTimer {
    int eventId = 0;
    Duration firstAlarm; // After entry.
    Duration altInterval;
    Duration nextAlarm;
    bool fired = false;
};

struct SweepEvent {
    int eventId = 0;
    std::string_view kind;
    Pid pid;
};

struct SweepEventThrow {
    int eventId = 0;
    std::string_view kind;
    std::string error;
};

struct SweepRecord {
    std::string map;
    int mapId = 0;
    bool actors = true;
    std::string entrance;
    std::string phase = "first-map";
    std::string loadStage;
    std::string loadError;
    std::vector<int> onLoadEvents;
    int onLoadThrowEvent = 0;
    int actorCount = -1;
    int actorsAlive = -1;
    std::vector<SweepTimer> timers;
    int frames = 0;
    Duration elapsed;
    Duration target;
    std::string tickStop;
    std::vector<int> nextFrameTimers;
    std::set<int> attackingMonsters;
    int plateEvents = 0;
    int clickEvents = 0;
    int otherFaceEvents = 0;
    int decorationEvents = 0;
    int missingEvents = 0;
    int eventsFired = 0;
    int currentEvent = 0;
    std::vector<SweepEventThrow> eventThrows;
};

static std::string jsonString(std::string_view value) {
    std::string result = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            result += fmt::format("\\u{:04x}", static_cast<unsigned char>(c));
        } else {
            result += c;
        }
    }
    return result + '"';
}

template<class Range, class Format>
static std::string jsonArray(const Range &range, Format format) {
    std::string result = "[";
    for (const auto &value : range) {
        if (result.size() > 1)
            result += ", ";
        result += format(value);
    }
    return result + ']';
}

static void writeSweepRecord(const std::filesystem::path &path, const SweepRecord &record) {
    // Rewritten after every step, so a process that dies mid-run leaves the step it died in.
    const auto number = [](int value) { return std::to_string(value); };
    std::string json = "{\n";
    json += fmt::format("  \"map\": {}, \"mapId\": {}, \"actors\": {}, \"entrance\": {},\n", jsonString(record.map), record.mapId,
                        record.actors, jsonString(record.entrance));
    json += fmt::format("  \"phase\": {}, \"loadStage\": {}, \"loadError\": {},\n", jsonString(record.phase), jsonString(record.loadStage),
                        jsonString(record.loadError));
    json += fmt::format("  \"onLoadEvents\": {}, \"onLoadThrowEvent\": {},\n", jsonArray(record.onLoadEvents, number), record.onLoadThrowEvent);
    json += fmt::format("  \"actorCount\": {}, \"actorsAlive\": {},\n", record.actorCount, record.actorsAlive);
    json += fmt::format("  \"timers\": {},\n", jsonArray(record.timers, [](const SweepTimer &timer) {
        return fmt::format("{{\"event\": {}, \"firstAlarmSeconds\": {}, \"altIntervalSeconds\": {}, \"fired\": {}}}", timer.eventId,
                           timer.firstAlarm.seconds(), timer.altInterval.seconds(), timer.fired);
    }));
    json += fmt::format("  \"frames\": {}, \"elapsedSeconds\": {}, \"targetSeconds\": {}, \"tickStop\": {},\n", record.frames,
                        record.elapsed.seconds(), record.target.seconds(), jsonString(record.tickStop));
    json += fmt::format("  \"nextFrameTimers\": {}, \"attackingMonsters\": {},\n", jsonArray(record.nextFrameTimers, number),
                        jsonArray(record.attackingMonsters, number));
    json += fmt::format("  \"plateEvents\": {}, \"clickEvents\": {}, \"otherFaceEvents\": {}, \"decorationEvents\": {},\n",
                        record.plateEvents, record.clickEvents, record.otherFaceEvents, record.decorationEvents);
    json += fmt::format("  \"missingEvents\": {}, \"eventsFired\": {}, \"currentEvent\": {},\n", record.missingEvents, record.eventsFired,
                        record.currentEvent);
    json += fmt::format("  \"eventThrows\": {}\n", jsonArray(record.eventThrows, [](const SweepEventThrow &value) {
        return fmt::format("{{\"event\": {}, \"kind\": {}, \"error\": {}}}", value.eventId, jsonString(value.kind), jsonString(value.error));
    }));
    json += "}\n";

    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file << json;
    }
    std::filesystem::rename(temporary, path);
}

static std::string currentExceptionText() {
    try {
        throw;
    } catch (const std::exception &e) {
        return e.what();
    } catch (...) {
        return "non-standard exception";
    }
}

static void completeEditableMM6Party() {
    for (Character &character : pParty->pCharacters) {
        for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
            const Skill skill = character.GetSkillIdxByOrder(order);
            if (skill != SKILL_INVALID && !character.pActiveSkills[skill])
                character.pActiveSkills[skill] = CombinedSkillValue::novice();
        }
        if (character.GetSkillIdxByOrder(3) == SKILL_INVALID)
            throw std::runtime_error("MM6 creation party lacks four skills");
    }
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &character : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                character.IncreaseAttribute(stat);
    if (CharacterCreation_GetUnspentAttributePointCount() != 0)
        throw std::runtime_error("MM6 creation party could not spend attribute points");
}

static void enterFirstMapFromNewGame(EngineController &game) {
    // Default party through the creation screen, then the first map in the real game loop. The test-only new-game
    // callback seeds the map cache from the loaded archives and writes no save.
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> chestOptIn;
    mm6::testing::setNewGameSaveOverride([] {
        auto firstMap = mm6::prepareNewGameMM6FromLoadedMaps();
        pMapDeltas.swap(firstMap.session.staged.worldAndVisuals.world.mapDeltas);
        mm6::chestTitleState() = firstMap.session.staged.worldAndVisuals.chestTitle;
    });
    game.runGameRoutine([&] { chestOptIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_PARTY_CREATION);
    game.runGameRoutine(completeEditableMM6Party);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    game.runGameRoutine([&] { chestOptIn.reset(); });
    mm6::testing::setNewGameSaveOverride({});
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void enterMapAtFirstShippedEntrance(EngineController &game, MapId map) {
    // Loads the map at the first MoveToMap any map script sends there, or at its party start without one.
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(pMapTable->pInfos[map].fileName);
    bool loaded = false;
    game.runGameRoutine([&] {
        for (Chest &chest : vChests)
            chest.position.reset(); // The previous map's chest positions would make the target's chest load refuse.
        engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
        mm6::ScopedChestMapLoadOptIn chestOptIn;
        PrepareWorld(0);
        loaded = true;
    });
    for (int tick = 0; tick < 256 && !loaded; ++tick)
        game.tick();
    ASSERT_TRUE(loaded);
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

static void restoreDefaultRendererProfile(EngineController &game) {
    // The next draw rebuilds the world arrays, and sprites a legacy draw cached as RGBA are dropped.
    applyDefaultRendererSettings(*engine->config);
    game.runGameRoutine([] {
        releaseCachedSpritesForTest();
        render->ReleaseTerrain();
    });
}

static std::vector<SweepTimer> loadedMapTimers() {
    // First alarm of every OnTimer and OnLongTimer, computed the way the event processor registers them on map load.
    const Time lastVisit = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;
    const Time now = pParty->GetPlayingTime();
    std::vector<SweepTimer> result;
    for (EvtOpcode type : {EVENT_OnTimer, EVENT_OnLongTimer}) {
        for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(type)) {
            const auto &timer = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.timer_descr;
            const Duration altInterval = Duration::fromSeconds(timer.alt_halfmin_interval * 30);
            Time alarm = now + altInterval;
            if (!altInterval) {
                const bool daily = !timer.is_yearly && !timer.is_monthly && !timer.is_weekly;
                const Duration timeInsideDay = daily ? Duration::fromHours(timer.daily_start_hour) + Duration::fromMinutes(timer.daily_start_minute) +
                                                       Duration::fromSeconds(timer.daily_start_second) : Duration();
                const Duration interval = timer.is_yearly ? Duration::fromYears(1) : timer.is_monthly ? Duration::fromDays(28) :
                                          timer.is_weekly ? Duration::fromDays(7) : Duration::fromDays(1);
                alarm = mm6::mapTimerFirstAlarm(type, interval, timeInsideDay, lastVisit, now);
            }
            const Duration firstAlarm = std::max(Duration(), alarm - now);
            result.push_back({trigger.eventId, firstAlarm, altInterval, firstAlarm});
        }
    }
    return result;
}

static std::vector<SweepEvent> loadedMapTriggerEvents(SweepRecord *record) {
    // Each face and decoration event of the loaded map that its script has, once. Pressure plates come first, then
    // clickable faces, faces that objects or monsters trigger, and decorations.
    std::vector<SweepEvent> plates, clicks, others, decorations;
    std::set<int> seen;
    const std::span<BLVFace> faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? std::span(pIndoor->faces) : std::span(pOutdoor->faces);
    for (int index = 0; index < faces.size(); ++index) {
        const BLVFace &face = faces[index];
        if (!face.eventId || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        if (face.attributes & FACE_PRESSURE_PLATE) {
            plates.push_back({face.eventId, "plate", Pid()});
        } else if (face.Clickable()) {
            clicks.push_back({face.eventId, "click", Pid(OBJECT_Face, index)});
        } else {
            others.push_back({face.eventId, "other-face", Pid()});
        }
    }
    for (int index = 0; index < pLevelDecorations.size(); ++index)
        if (pLevelDecorations[index].uEventID)
            decorations.push_back({pLevelDecorations[index].uEventID, "decoration", Pid(OBJECT_Decoration, index)});

    std::vector<SweepEvent> result;
    for (const std::vector<SweepEvent> *group : {&plates, &clicks, &others, &decorations}) {
        for (const SweepEvent &event : *group) {
            if (!seen.insert(event.eventId).second)
                continue;
            if (!engine->_localEventMap.hasEvent(event.eventId)) {
                record->missingEvents++; // The map data names an event its script doesn't have.
                continue;
            }
            result.push_back(event);
            int &count = group == &plates ? record->plateEvents : group == &clicks ? record->clickEvents :
                         group == &others ? record->otherFaceEvents : record->decorationEvents;
            count++;
        }
    }
    return result;
}

static std::set<int> attackingMonsters() {
    std::set<int> result;
    for (const Actor &actor : pActors)
        if (actor.aiState == AttackingMelee || actor.aiState == AttackingRanged1 || actor.aiState == AttackingRanged2 ||
            actor.aiState == AttackingRanged3 || actor.aiState == AttackingRanged4)
            result.insert(std::to_underlying(actor.monsterInfo.id));
    return result;
}

static std::optional<int> parseSweepNumber(std::string_view text) {
    if (text.empty())
        return std::nullopt;
    int result = 0;
    const char *end = text.data() + text.size();
    const auto [last, error] = std::from_chars(text.data(), end, result);
    if (error != std::errc() || last != end || result < 0)
        return std::nullopt;
    return result;
}

static std::optional<std::vector<int>> parseSweepIdList(std::string_view text) {
    std::vector<int> result;
    if (text.empty())
        return result;
    while (true) {
        const size_t comma = text.find(',');
        const std::optional<int> id = parseSweepNumber(text.substr(0, comma));
        if (!id)
            return std::nullopt;
        result.push_back(*id);
        if (comma == std::string_view::npos)
            return result;
        text.remove_prefix(comma + 1);
    }
}

TEST(MM6MapSweepSettings, ParsesNonNegativeIntegersAndRejectsMalformedValues) {
    // Sweep frame budgets and skip lists read malformed and overflowing values as other numbers.
    EXPECT_EQ(parseSweepNumber("0"), 0);
    EXPECT_EQ(parseSweepNumber("3000"), 3000);
    EXPECT_EQ(parseSweepNumber("2147483647"), std::numeric_limits<int>::max());
    EXPECT_FALSE(parseSweepNumber(std::string_view{}));
    for (std::string_view text : {"", "-1", "+5", " 5", "5 ", "150x", "x", "1.5", "0x10", "2147483648", "99999999999999999999"})
        EXPECT_FALSE(parseSweepNumber(text)) << '"' << text << '"';

    EXPECT_EQ(parseSweepIdList(""), std::vector<int>());
    EXPECT_EQ(parseSweepIdList("42"), std::vector<int>({42}));
    EXPECT_EQ(parseSweepIdList("7,0,2147483647"), std::vector<int>({7, 0, std::numeric_limits<int>::max()}));
    for (std::string_view text : {",", "1,", ",1", "1,,2", "1, 2", "1;2", "1,x", "1,-2", "1,2147483648"})
        EXPECT_FALSE(parseSweepIdList(text)) << '"' << text << '"';
}

GAME_TEST(MM6MapSweep, DISABLED_EnterTickAndFireEvents) {
    // Sweeps one MM6 map per process for throws, for tools/run_mm6_map_sweep.py. ENROTH_MM6_MAP_SWEEP_MAP names the
    // map by ID or file name, or is "list" to write every map's ID and file name instead. ENROTH_MM6_MAP_SWEEP_RESULT
    // is the file to write. Optional: ENROTH_MM6_MAP_SWEEP_NO_ACTORS=1 loads the map without actors,
    // ENROTH_MM6_MAP_SWEEP_MAX_FRAMES caps the timer wait at that many frames instead of 3000,
    // ENROTH_MM6_MAP_SWEEP_SKIP_TIMERS=1 skips the wait, and ENROTH_MM6_MAP_SWEEP_SKIP_EVENTS lists event IDs not to run.
    // The party enters the first map through New Game, then the target map at its first shipped entrance. The map's
    // on-load events run as part of the load. One frame runs, then frames until
    // every timer has fired once, then each face and decoration event is run once without input, with the party
    // restored after each. A throw that escapes the game loop ends the process, the runner takes it from the
    // log and the record says which step it happened in.
    const char *mapValue = std::getenv("ENROTH_MM6_MAP_SWEEP_MAP");
    const char *resultValue = std::getenv("ENROTH_MM6_MAP_SWEEP_RESULT");
    if (!mapValue || !resultValue)
        GTEST_SKIP() << "Set ENROTH_MM6_MAP_SWEEP_MAP and ENROTH_MM6_MAP_SWEEP_RESULT";
    const char *noActorsValue = std::getenv("ENROTH_MM6_MAP_SWEEP_NO_ACTORS");
    const char *maxFramesValue = std::getenv("ENROTH_MM6_MAP_SWEEP_MAX_FRAMES");
    const std::optional<int> maxFrames = maxFramesValue ? parseSweepNumber(maxFramesValue) : std::optional<int>(3000);
    ASSERT_TRUE(maxFrames) << "ENROTH_MM6_MAP_SWEEP_MAX_FRAMES must be a non-negative integer, got \"" << maxFramesValue << '"';
    const char *skipTimersValue = std::getenv("ENROTH_MM6_MAP_SWEEP_SKIP_TIMERS");
    const bool skipTimers = skipTimersValue && std::string_view(skipTimersValue) == "1";
    const char *skipEventsValue = std::getenv("ENROTH_MM6_MAP_SWEEP_SKIP_EVENTS");
    const std::optional<std::vector<int>> skipEvents = parseSweepIdList(skipEventsValue ? skipEventsValue : "");
    ASSERT_TRUE(skipEvents) << "ENROTH_MM6_MAP_SWEEP_SKIP_EVENTS must be comma-separated non-negative integers, got \""
                            << skipEventsValue << '"';
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_TRUE(window->nativeHandle() == nullptr || !window->isVisible());
    if (std::string_view(mapValue) == "list") {
        std::ofstream mapList(resultValue, std::ios::binary | std::ios::trunc);
        for (MapId id : pMapTable->pInfos.indices())
            if (isMapOutdoor(GameTitle::MM6, id) || isMapIndoor(GameTitle::MM6, id))
                mapList << std::to_underlying(id) << ' ' << pMapTable->pInfos[id].fileName << '\n';
        return;
    }

    const MapId map = mm6MapByNameOrId(mapValue);
    ASSERT_NE(map, MAP_INVALID) << mapValue;
    ASSERT_TRUE(isMapOutdoor(GameTitle::MM6, map) || isMapIndoor(GameTitle::MM6, map)) << mapValue;
    const std::filesystem::path resultPath(resultValue);
    SweepRecord record;
    record.map = pMapTable->pInfos[map].fileName;
    record.mapId = std::to_underlying(map);
    record.actors = !(noActorsValue && std::string_view(noActorsValue) == "1");
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(record.map);
    record.entrance = entrance ? entrance->source : "Party Start";
    writeSweepRecord(resultPath, record);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;

    record.phase = "load";
    writeSweepRecord(resultPath, record);
    bool finished = false;
    game.runGameRoutine([&] {
        try {
            engine->config->debug.NoActors.setValue(!record.actors);
            for (Chest &chest : vChests)
                chest.position.reset(); // The first map's chest positions would make the target's chest load refuse.
            engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
            mm6::ScopedChestMapLoadOptIn chestOptIn;
            PrepareWorld(0);
        } catch (...) {
            record.loadError = currentExceptionText();
            // DoPrepareWorld clears the pending transition right before the on-load events.
            record.loadStage = engine->_pendingTransition ? "prepare" : "on-load events";
        }
        finished = true;
    });
    for (int tick = 0; tick < 256 && !finished; ++tick)
        game.tick();
    ASSERT_TRUE(finished);

    const Time entryTime = pParty->GetPlayingTime();
    game.runGameRoutine([&] {
        for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(EVENT_OnMapReload))
            record.onLoadEvents.push_back(trigger.eventId);
        record.timers = loadedMapTimers();
        record.actorCount = pActors.size();
        record.actorsAlive = std::ranges::count_if(pActors, [](const Actor &actor) { return actor.aiState != Dead && actor.aiState != Removed; });
        if (record.loadStage != "on-load events")
            return;
        for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(EVENT_OnMapReload)) {
            try {
                runEvent(EvtContext(EVT_SOURCE_MAP, trigger.eventId, Pid(), /* duringMapLoad = */ true), trigger.eventStep + 1);
            } catch (...) {
                record.onLoadThrowEvent = trigger.eventId;
                return;
            }
        }
    });
    if (!record.loadError.empty()) {
        record.phase = "load failed";
        writeSweepRecord(resultPath, record);
        return;
    }
    EXPECT_EQ(engine->_currentLoadedMapId, map);

    record.phase = "frame";
    writeSweepRecord(resultPath, record);
    game.tick();

    // The event processor checks timers once 30 game seconds have passed since its last check, the first one after
    // entry. A frame checks them before it advances the party's time, so it sees the time the previous frame left.
    const Duration checkInterval = Duration::fromSeconds(30);
    Duration lastCheck;
    for (const SweepTimer &timer : record.timers)
        record.target = std::max(record.target, timer.firstAlarm + checkInterval);
    record.phase = "timers";
    record.frames = 1;
    Duration previousElapsed;
    int stalledFrames = 0;
    while (true) {
        record.elapsed = pParty->GetPlayingTime() - entryTime;
        const bool checkNext = record.elapsed - lastCheck >= checkInterval;
        record.nextFrameTimers.clear();
        if (checkNext)
            for (const SweepTimer &timer : record.timers)
                if (timer.nextAlarm <= record.elapsed)
                    record.nextFrameTimers.push_back(timer.eventId);
        record.attackingMonsters = attackingMonsters();
        stalledFrames = record.elapsed == previousElapsed ? stalledFrames + 1 : 0;
        previousElapsed = record.elapsed;
        if (skipTimers) {
            record.tickStop = "skipped";
        } else if (record.timers.empty()) {
            record.tickStop = "no timers";
        } else if (std::ranges::all_of(record.timers, &SweepTimer::fired)) {
            record.tickStop = "all timers fired";
        } else if (record.frames >= *maxFrames) {
            record.tickStop = "frame cap";
        } else if (stalledFrames >= 50) {
            record.tickStop = "game time stopped";
        } else if (engine->_currentLoadedMapId != map) {
            record.tickStop = "map changed";
        }
        writeSweepRecord(resultPath, record);
        if (!record.tickStop.empty())
            break;
        game.tick();
        record.frames++;
        if (!checkNext)
            continue;
        lastCheck = record.elapsed;
        for (SweepTimer &timer : record.timers) {
            if (timer.nextAlarm > lastCheck)
                continue;
            timer.fired = true;
            timer.nextAlarm = timer.altInterval ? lastCheck + timer.altInterval : Duration::fromYears(100);
        }
    }
    record.nextFrameTimers.clear();
    record.attackingMonsters.clear();

    record.phase = "events";
    std::vector<SweepEvent> events;
    game.runGameRoutine([&] { events = loadedMapTriggerEvents(&record); });
    writeSweepRecord(resultPath, record);
    for (const SweepEvent &event : events) {
        if (std::ranges::contains(*skipEvents, event.eventId))
            continue;
        record.currentEvent = event.eventId;
        writeSweepRecord(resultPath, record);
        game.runGameRoutine([&] {
            const Party party = *pParty;
            try {
                runEvent(EvtContext(EVT_SOURCE_MAP, event.eventId, event.pid));
            } catch (...) {
                record.eventThrows.push_back({event.eventId, event.kind, currentExceptionText()});
            }
            *pParty = party;
            pGUIWindow_BranchlessDialogue.reset(); // Dropped unanswered, an MM6 question refuses to open over another.
            current_screen_type = SCREEN_GAME;
            engine->_pendingTransition.reset();
            uGameState = GAME_STATE_PLAYING;
        });
        record.eventsFired++;
    }
    record.currentEvent = 0;
    record.phase = "done";
    writeSweepRecord(resultPath, record);
}

struct CombatSweepMonster {
    int id = 0;
    int count = 0;
    int missile1 = 0;
    int missile2 = 0;
    int spell = 0;
    int special = 0;
    bool placed = false;
    bool attacked = false;
    int frames = 0;
    int hpLost = 0;
    std::set<int> projectiles;
};

struct CombatSweepRecord {
    std::string map;
    int mapId = 0;
    std::string entrance;
    std::string phase = "first-map";
    std::string loadError;
    std::vector<CombatSweepMonster> monsters;
    int currentMonster = 0;
    std::set<int> attackingMonsters;
};

static void writeCombatSweepRecord(const std::filesystem::path &path, const CombatSweepRecord &record) {
    // Rewritten after every monster, so a process that dies mid-run leaves the monster it died on.
    const auto number = [](int value) { return std::to_string(value); };
    std::string json = "{\n";
    json += fmt::format("  \"map\": {}, \"mapId\": {}, \"entrance\": {},\n", jsonString(record.map), record.mapId, jsonString(record.entrance));
    json += fmt::format("  \"phase\": {}, \"loadError\": {}, \"currentMonster\": {}, \"attackingMonsters\": {},\n", jsonString(record.phase),
                        jsonString(record.loadError), record.currentMonster, jsonArray(record.attackingMonsters, number));
    json += fmt::format("  \"monsters\": {}\n", jsonArray(record.monsters, [&](const CombatSweepMonster &monster) {
        return fmt::format("{{\"id\": {}, \"count\": {}, \"missile1\": {}, \"missile2\": {}, \"spell\": {}, \"special\": {}, \"placed\": {}, "
                           "\"attacked\": {}, \"frames\": {}, \"hpLost\": {}, \"projectiles\": {}}}", monster.id, monster.count,
                           monster.missile1, monster.missile2, monster.spell, monster.special, monster.placed, monster.attacked,
                           monster.frames, monster.hpLost, jsonArray(monster.projectiles, number));
    }));
    json += "}\n";

    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file << json;
    }
    std::filesystem::rename(temporary, path);
}

static std::optional<Vec3f> combatSweepPartySpot(const Actor &actor) {
    // A spot 400 to 1200 units from the monster, on a floor near its height, that it can see.
    const Vec3f eye = actor.pos + Vec3f(0, 0, actor.height * 0.75f);
    for (float distance : {800.0f, 1200.0f, 400.0f}) {
        for (int step = 0; step < 16; ++step) {
            const float angle = step * std::numbers::pi_v<float> / 8;
            Vec3f spot = actor.pos + Vec3f(std::cos(angle) * distance, std::sin(angle) * distance, 0);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                const int sector = pIndoor->GetSector(spot + Vec3f(0, 0, 40));
                if (!sector)
                    continue;
                const float floor = BLV_GetFloorLevel(spot + Vec3f(0, 0, 40), sector);
                if (floor <= -29000 || std::abs(floor - actor.pos.z) > 300)
                    continue;
                spot.z = floor + 1;
            } else {
                bool onWater = false;
                int face = 0;
                const float floor = ODM_GetFloorLevel(spot, &onWater, &face);
                if (onWater || std::abs(floor - actor.pos.z) > 300)
                    continue;
                spot.z = floor + 1;
            }
            if (Check_LineOfSight(spot + Vec3f(0, 0, pParty->eyeLevel), eye))
                return spot;
        }
    }
    return std::nullopt;
}

GAME_TEST(MM6MapSweep, DISABLED_MonstersAttackParty) {
    // Lets each kind of monster on one MM6 map attack the party, one process per map, for tools/run_mm6_combat_sweep.py.
    // ENROTH_MM6_COMBAT_SWEEP_MAP names the map by ID or file name and ENROTH_MM6_COMBAT_SWEEP_RESULT is the file to
    // write. Optional: ENROTH_MM6_COMBAT_SWEEP_FRAMES is the number of frames each kind gets, 150 by default, and
    // ENROTH_MM6_COMBAT_SWEEP_SKIP_MONSTERS lists monster IDs to leave out. The party enters the first map through New
    // Game, then the target map the way the event sweep does. For each monster ID on the map, only its own actors stay,
    // they turn hostile, and the party stands at a spot one of them can see, with health no monster takes in time. A
    // throw that escapes the game loop ends the process, and the record names the monster it happened with.
    const char *mapValue = std::getenv("ENROTH_MM6_COMBAT_SWEEP_MAP");
    const char *resultValue = std::getenv("ENROTH_MM6_COMBAT_SWEEP_RESULT");
    if (!mapValue || !resultValue)
        GTEST_SKIP() << "Set ENROTH_MM6_COMBAT_SWEEP_MAP and ENROTH_MM6_COMBAT_SWEEP_RESULT";
    const char *framesValue = std::getenv("ENROTH_MM6_COMBAT_SWEEP_FRAMES");
    const std::optional<int> frames = framesValue ? parseSweepNumber(framesValue) : std::optional<int>(150);
    ASSERT_TRUE(frames) << "ENROTH_MM6_COMBAT_SWEEP_FRAMES must be a non-negative integer, got \"" << framesValue << '"';
    const char *skipMonstersValue = std::getenv("ENROTH_MM6_COMBAT_SWEEP_SKIP_MONSTERS");
    const std::optional<std::vector<int>> skipMonsters = parseSweepIdList(skipMonstersValue ? skipMonstersValue : "");
    ASSERT_TRUE(skipMonsters) << "ENROTH_MM6_COMBAT_SWEEP_SKIP_MONSTERS must be comma-separated non-negative integers, got \""
                              << skipMonstersValue << '"';
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);

    const MapId map = mm6MapByNameOrId(mapValue);
    ASSERT_NE(map, MAP_INVALID) << mapValue;
    const std::filesystem::path resultPath(resultValue);
    CombatSweepRecord record;
    record.map = pMapTable->pInfos[map].fileName;
    record.mapId = std::to_underlying(map);
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(record.map);
    record.entrance = entrance ? entrance->source : "Party Start";
    writeCombatSweepRecord(resultPath, record);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;

    record.phase = "load";
    writeCombatSweepRecord(resultPath, record);
    bool finished = false;
    game.runGameRoutine([&] {
        try {
            for (Chest &chest : vChests)
                chest.position.reset(); // The first map's chest positions would make the target's chest load refuse.
            engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
            mm6::ScopedChestMapLoadOptIn chestOptIn;
            PrepareWorld(0);
        } catch (...) {
            record.loadError = currentExceptionText();
        }
        finished = true;
    });
    for (int tick = 0; tick < 256 && !finished; ++tick)
        game.tick();
    ASSERT_TRUE(finished);
    if (!record.loadError.empty()) {
        record.phase = "load failed";
        writeCombatSweepRecord(resultPath, record);
        return;
    }
    ASSERT_EQ(engine->_currentLoadedMapId, map);

    const std::deque<Actor> actors = pActors;
    const Party party = *pParty;
    std::map<int, CombatSweepMonster> census;
    for (const Actor &actor : actors) {
        if (actor.aiState == Dead || actor.aiState == Removed || actor.monsterInfo.id == MONSTER_INVALID)
            continue;
        CombatSweepMonster &monster = census[std::to_underlying(actor.monsterInfo.id)];
        monster.id = std::to_underlying(actor.monsterInfo.id);
        monster.count++;
        monster.missile1 = std::to_underlying(actor.monsterInfo.attack1MissileType);
        monster.missile2 = actor.monsterInfo.attack2Chance ? std::to_underlying(actor.monsterInfo.attack2MissileType) : 0;
        monster.spell = actor.monsterInfo.spell1UseChance ? std::to_underlying(actor.monsterInfo.spell1Id) : 0;
        monster.special = actor.monsterInfo.specialAttackLevel ? std::to_underlying(actor.monsterInfo.specialAttackType) : 0;
    }
    for (const auto &[id, monster] : census)
        record.monsters.push_back(monster);

    record.phase = "combat";
    for (CombatSweepMonster &monster : record.monsters) {
        if (std::ranges::contains(*skipMonsters, monster.id))
            continue;
        record.currentMonster = monster.id;
        record.attackingMonsters.clear();
        writeCombatSweepRecord(resultPath, record);
        game.runGameRoutine([&] {
            pActors = actors;
            *pParty = party;
            for (SpriteObject &sprite : pSpriteObjects)
                sprite = SpriteObject();
            std::optional<Vec3f> spot;
            for (Actor &actor : pActors) {
                if (std::to_underlying(actor.monsterInfo.id) != monster.id || actor.aiState == Dead || actor.aiState == Removed) {
                    actor.aiState = Removed;
                    continue;
                }
                actor.attributes |= ACTOR_AGGRESSOR;
                actor.monsterInfo.hostilityType = HOSTILITY_LONG;
                if (!spot)
                    spot = combatSweepPartySpot(actor);
            }
            monster.placed = spot.has_value();
            if (spot) {
                pParty->pos = *spot;
                pParty->uFallStartZ = spot->z;
            }
            for (Character &character : pParty->pCharacters)
                character.health = 30000;
        });
        if (!monster.placed)
            continue;
        for (int frame = 0; frame < *frames && engine->_currentLoadedMapId == map; ++frame) {
            record.attackingMonsters = attackingMonsters();
            monster.attacked |= !record.attackingMonsters.empty();
            if (frame % 10 == 0)
                writeCombatSweepRecord(resultPath, record);
            game.tick();
            monster.frames++;
            for (const SpriteObject &sprite : pSpriteObjects)
                if (sprite.spriteId != SPRITE_NULL && sprite.spell_caster_pid.type() == OBJECT_Actor)
                    monster.projectiles.insert(std::to_underlying(sprite.spriteId));
        }
        monster.hpLost = 4 * 30000 - std::ranges::fold_left(pParty->pCharacters, 0, [](int sum, const Character &c) { return sum + c.health; });
    }
    record.currentMonster = 0;
    record.attackingMonsters.clear();
    record.phase = "done";
    writeCombatSweepRecord(resultPath, record);
}

// Capture-only sampler experiment. The isolated 512px, one-layer array contains the generated ceiling.
// Run on the game thread after the first world draw has created and bound the dungeon arrays.
static void applyCeilingCaptureFilter(std::string_view profile, bool generatedWorld = false) {
    const std::map<std::string_view, std::array<float, 3>> profiles = {
        {"off", {0, 1000, 1}}, {"full", {0, 1000, 1}},
        {"cap2", {0, 2, 1}}, {"cap4", {0, 4, 1}}, {"bias05", {-0.5f, 1000, 1}},
        {"aniso4", {0, 1000, 4}}, {"aniso8", {0, 1000, 8}}, {"aniso16", {0, 1000, 16}},
        {"aniso16-bias025", {-0.25f, 1000, 16}}, {"aniso16-bias05", {-0.5f, 1000, 16}}
    };
    auto entry = profiles.find(profile);
    ASSERT_NE(entry, profiles.end()) << profile;
    float bias = entry->second[0];
    float maxLod = entry->second[1];
    float anisotropy = entry->second[2];

    // EXT_texture_filter_anisotropic tokens are not in the generated core-only GLAD headers.
    constexpr GLenum maxAnisotropyToken = 0x84FF;
    constexpr GLenum textureAnisotropyToken = 0x84FE;
    bool supported = false;
    GLint extensionCount = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensionCount);
    for (int i = 0; i < extensionCount; i++) {
        const char *extension = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
        if (extension && std::string_view(extension) == "GL_EXT_texture_filter_anisotropic")
            supported = true;
    }
    float limit = 1.0f;
    if (supported)
        glGetFloatv(maxAnisotropyToken, &limit);
    ASSERT_TRUE(anisotropy == 1.0f || supported);
    anisotropy = std::min(anisotropy, limit);

    GLint active = 0;
    GLint units = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
    std::set<GLint> visited;
    std::vector<GLuint> textures;
    if (generatedWorld) {
        auto *gl = dynamic_cast<OpenGLRenderer *>(render);
        ASSERT_NE(gl, nullptr);
        textures = gl->worldTextureArraysForTest();
    } else {
        for (int unit = 0; unit < std::min(16, units); unit++) {
            glActiveTexture(GL_TEXTURE0 + unit);
            GLint texture = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &texture);
            if (texture) textures.push_back(texture);
        }
    }
    glActiveTexture(GL_TEXTURE0);
    GLint originalBinding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &originalBinding);
    int affected = 0;
    for (GLuint texture : textures) {
        if (!texture || !visited.insert(texture).second)
            continue;
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        GLint width = 0, height = 0, layers = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
        if (generatedWorld ? (width <= 0 || height <= 0 || layers <= 0) : (width != 512 || height != 512 || layers != 1))
            continue;
        if (profile != "off") {
            // The renderer no longer builds a mip chain with world_texture_mipmaps off, as in the legacy capture
            // baseline. Build it here so a mipmap filter never samples an incomplete texture.
            GLint level1Width = 0, maxLevel = 0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 1, GL_TEXTURE_WIDTH, &level1Width);
            glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, &maxLevel);
            ASSERT_NE(maxLevel, 0) << "Renderer fell back from mipmaps for this array";
            if (level1Width == 0 && width > 1)
                glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            ASSERT_EQ(glGetError(), GL_NO_ERROR);
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, profile == "off" ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_LOD_BIAS, bias);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LOD, maxLod);
        if (supported)
            glTexParameterf(GL_TEXTURE_2D_ARRAY, textureAnisotropyToken, anisotropy);
        float actualBias = 0, actualMax = 0, actualAnisotropy = 1;
        glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_LOD_BIAS, &actualBias);
        glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LOD, &actualMax);
        if (supported)
            glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, textureAnisotropyToken, &actualAnisotropy);
        EXPECT_FLOAT_EQ(actualBias, bias);
        EXPECT_FLOAT_EQ(actualMax, maxLod);
        EXPECT_FLOAT_EQ(actualAnisotropy, anisotropy);
        fmt::print("{} sampler {}: bias={}, max_lod={}, anisotropy={} (device max {}), array={}x{}x{}\n",
                   generatedWorld ? "world" : "ceiling", profile, actualBias, actualMax, actualAnisotropy, limit,
                   width, height, layers);
        affected++;
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, originalBinding);
    glActiveTexture(active);
    if (generatedWorld) {
        ASSERT_GT(affected, 0);
    } else {
        ASSERT_EQ(affected, 1);
    }
}

// Explicit private motion mode on the existing exact-filter hidden capture admission. No simulation ticks.
static void captureCeilingMotion(EngineController &game, const char *capturePath) {
    const std::filesystem::path root = std::filesystem::path(capturePath).parent_path();
    ASSERT_TRUE(std::filesystem::is_directory(root));
    Vec3f initialPos;
    int yaw = 0, pitch = 0, sector = 0;
    Timer initialGameTimer, initialAnimTimer;
    game.runGameRoutine([&] {
        initialPos = pParty->pos;
        yaw = pParty->_viewYaw;
        pitch = pParty->_viewPitch;
        initialGameTimer = *gameTimer;
        initialAnimTimer = *animTimer;
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
            sector = pIndoor->GetSector(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z);
        window->setGrabsMouse(false);
        window->setMouseRelative(false);
    });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([&] {
        pParty->pos = initialPos;
        pParty->_viewYaw = yaw;
        pParty->_viewPitch = pitch;
        *gameTimer = initialGameTimer;
        *animTimer = initialAnimTimer;
    }));
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        ASSERT_GT(sector, 0);
    const float angle = yaw * (2.0f * std::numbers::pi_v<float> / 2048.0f);
    const Vec3f forward(std::cos(angle), std::sin(angle), 0);
    const Vec3f right(std::sin(angle), -std::cos(angle), 0);
    const bool walk = std::getenv("MM6_CAPTURE_WALKING_KNIGHT") != nullptr;
    std::deque<Actor> originalActors;
    int walkActorId = -1;
    if (walk) {
        ASSERT_EQ(std::string_view(std::getenv("MM6_CAPTURE_WALKING_KNIGHT")), "1");
        ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
        game.runGameRoutine([&] {
            originalActors = pActors;
            clearActorsForTest();
            // Controller spawn helpers tick the simulation. This graphics-only fixture constructs its actor directly.
            pActors.emplace_back();
            Actor *actor = &pActors.back();
            actor->id = 0;
            actor->hp = 100;
            actor->monsterId = static_cast<MonsterId>(93);
            actor->monsterInfo.id = actor->monsterId;
            actor->pos = initialPos + forward * 512.0f;
            actor->sectorId = pIndoor->GetSector(actor->pos);
            actor->PrepareSprites(0);
            walkActorId = actor->id;
            // Use the actor-local action clock for these walk frames. The normal walking channel uses world time.
            actor->spriteIds[ANIM_Bored] = actor->spriteIds[ANIM_Walking];
            actor->currentActionAnimation = ANIM_Bored;
        });
    }
    MM_AT_SCOPE_EXIT(if (walk) game.runGameRoutine([&] { pActors = std::move(originalActors); }));
    std::ofstream metadata(root / "frames.csv");
    ASSERT_TRUE(metadata.good());
    metadata << "path,index,seconds,x,y,z,yaw,pitch,camera_x,camera_y,camera_z,focal_pixels,center_x,center_y,fov_y,aspect,near,far,sector\n";
    std::vector<Color> stationaryPixels;
    std::ofstream visibleAssets;
    if (const char *inventory = std::getenv("MM6_CAPTURE_VISIBLE_ASSETS")) {
        ASSERT_EQ(std::string_view(inventory), "1");
        ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
        visibleAssets.open(root / "visible-assets.csv");
        ASSERT_TRUE(visibleAssets.good());
        visibleAssets << "path,index,kind,resource,face,width,height\n";
    }
    std::ofstream actorMetadata;
    if (walk) {
        actorMetadata.open(root / "actor-frames.csv");
        actorMetadata << "path,index,x,y,z,yaw,animation_ticks,octant\n";
    }
    for (std::string_view path : {"stationary", "lateral", "forward"}) {
        const int count = path == "stationary" ? 8 : 96;
        for (int i = 0; i < count; i++) {
            const float phase = 2.0f * std::numbers::pi_v<float> * i / (count - 1);
            Vec3f offset;
            if (path == "lateral")
                offset = right * (24.0f * std::sin(phase));
            if (path == "forward")
                offset = forward * (48.0f * (1.0f - std::cos(phase)));
            if (i == count - 1)
                offset = Vec3f();
            game.runGameRoutine([&] {
                pParty->pos = initialPos + offset;
                pParty->_viewYaw = yaw;
                pParty->_viewPitch = pitch;
                // HUD draw routines consume dt too. Copying a fixed nonzero dt would still advance reactions.
                gameTimer->restorePausedSimulationTime(initialGameTimer.time());
                animTimer->restorePausedSimulationTime(initialAnimTimer.time());
                if (walk) {
                    Actor &actor = pActors[walkActorId];
                    const float actorPhase = path == "stationary" ? 0 : phase;
                    actor.pos = initialPos + forward * 512.0f + right * (96.0f * std::sin(actorPhase));
                    if (i == count - 1 || path == "stationary")
                        actor.pos = initialPos + forward * 512.0f;
                    actor.sectorId = pIndoor->GetSector(actor.pos);
                    ASSERT_GT(actor.sectorId, 0);
                    actor.pos.z = BLV_GetFloorLevel(actor.pos + Vec3f(0, 0, 256), actor.sectorId) + 1;
                    actor.yawAngle = (yaw + (std::cos(actorPhase) >= 0 ? -512 : 512)) & 2047;
                    actor.currentActionAnimation = ANIM_Bored;
                    actor.currentActionTime = Duration::fromTicks(path == "stationary" ? 0 : ((i * 480 / 95) % 96));
                }
            });
            // Outdoor lights are stacked after the world draw. Settle their previous-frame position at night.
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && (pParty->uCurrentHour < 5 || pParty->uCurrentHour >= 21))
                drawOffscreenGameFrame(game);
            RgbaImage frame = drawOffscreenGameFrame(game);
            game.runGameRoutine([&] {
                ASSERT_FALSE(window->isVisible());
                ASSERT_FALSE(window->grabsMouse());
                ASSERT_FALSE(window->isMouseRelative());
                ASSERT_EQ(glGetError(), GL_NO_ERROR);
                if (visibleAssets.is_open()) {
                    for (unsigned j = 0; j < pBspRenderer->num_faces; j++) {
                        const BLVFace &face = pIndoor->faces[pBspRenderer->faces[j].uFaceID];
                        if (face.isPortal() || face.Invisible() || !face.GetTexture())
                            continue;
                        visibleAssets << fmt::format("{},{},face,{},{},{},{}\n", path, i, face.GetTexture()->name(),
                            pBspRenderer->faces[j].uFaceID, face.GetTexture()->width(), face.GetTexture()->height());
                    }
                    for (unsigned j = 0; j < render->uNumBillboardsToDraw; j++) {
                        GraphicsImage *texture = render->pSortedBillboardRenderListD3D[j]->texture;
                        visibleAssets << fmt::format("{},{},billboard,{},-1,{},{}\n", path, i,
                            texture ? texture->name() : "effpar03", texture ? texture->width() : 0, texture ? texture->height() : 0);
                    }
                }
                if (walk) {
                    const Actor &actor = pActors[walkActorId];
                    const int angleToCamera = TrigLUT.atan2(actor.pos.x - pCamera3D->vCameraPos.x,
                        actor.pos.y - pCamera3D->vCameraPos.y);
                    const int octant = ((1024 + 128 + actor.yawAngle - angleToCamera) >> 8) & 7;
                    ASSERT_TRUE(octant == 2 || octant == 6) << "Only the generated side walk views are admitted";
                    actorMetadata << fmt::format("{},{},{},{},{},{},{},{}\n", path, i, actor.pos.x, actor.pos.y,
                        actor.pos.z, actor.yawAngle, actor.currentActionTime.ticks(), octant);
                }
                if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
                    ASSERT_EQ(pIndoor->GetSector(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z), sector) << path << ":" << i;
                metadata << fmt::format("{},{},{:.9g},{:.9g},{:.9g},{:.9g},{},{},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{}\n",
                    path, i, i / 24.0, pParty->pos.x, pParty->pos.y, pParty->pos.z, yaw, pitch,
                    pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z,
                    pCamera3D->ViewPlaneDistPixels, pCamera3D->screenCenterX, pCamera3D->screenCenterY,
                    pCamera3D->fov_y_deg, pCamera3D->aspect, pCamera3D->GetNearClip(), pCamera3D->GetFarClip(), sector);
            });
            if (::testing::Test::HasFatalFailure())
                return;
            ASSERT_EQ(frame.size(), Sizei(640, 480));
            if (path == "stationary") {
                if (i == 0) {
                    stationaryPixels.assign(frame.pixels().begin(), frame.pixels().end());
                } else {
                    ASSERT_TRUE(std::equal(stationaryPixels.begin(), stationaryPixels.end(), frame.pixels().begin()))
                        << "Stationary control changed before motion capture";
                }
            }
            const std::string output = (root / fmt::format("{}-{:03}.png", path, i)).string();
            ASSERT_TRUE(isOffscreenCapturePath(output.c_str()));
            writeOffscreenCapture(output.c_str(), frame);
        }
    }
    metadata.close();
    ASSERT_TRUE(metadata.good());
    if (visibleAssets.is_open()) {
        visibleAssets.close();
        ASSERT_TRUE(visibleAssets.good());
    }
}

// Draw cost only: no screenshot, PNG encoder, buffer swap, frame limiter or gameplay tick in the timed region.
static void benchmarkCeilingFiltering(EngineController &game, const char *capturePath, bool generatedWorld) {
    // Asset/storage bundle comparisons run in separate, externally counterbalanced processes.
    // Preserve the original within-process filtering comparison when no fixed profile is requested.
    const char *fixedProfile = std::getenv("MM6_RENDER_BENCHMARK_PROFILE");
    if (fixedProfile) {
        ASSERT_TRUE(generatedWorld);
        ASSERT_TRUE(std::string_view(fixedProfile) == "off" || std::string_view(fixedProfile) == "aniso16");
        ASSERT_NE(std::getenv("MM6_WORLD_FILTER_CAPTURE"), nullptr);
        ASSERT_EQ(std::string_view(fixedProfile), std::string_view(std::getenv("MM6_WORLD_FILTER_CAPTURE")));
    }
    const auto root = std::filesystem::path(capturePath).parent_path();
    std::ofstream output(root / "performance.csv");
    ASSERT_TRUE(output.good());
    output << "round,order,profile,path,index,submit_ms,synchronized_frame_ms,gpu_ms\n";
    std::ofstream poses;
    if (fixedProfile) {
        poses.open(root / "performance-poses.csv");
        ASSERT_TRUE(poses.good());
        poses << "path,index,party_x,party_y,party_z,yaw,pitch,camera_x,camera_y,camera_z,fov,aspect,near,far\n";
    }
    Vec3f originalPos;
    Timer originalGameTimer, originalAnimTimer;
    GLuint query = 0;
    GLint queryBits = 0;
    game.runGameRoutine([&] {
        originalPos = pParty->pos;
        originalGameTimer = *gameTimer;
        originalAnimTimer = *animTimer;
        glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &queryBits);
        if (queryBits > 0)
            glGenQueries(1, &query);
        std::ofstream device(root / "performance-device.txt");
        device << "renderer=" << glGetString(GL_RENDERER) << "\nversion=" << glGetString(GL_VERSION)
               << "\ntimer_query_bits=" << queryBits << "\nresolution=640x480\n"
               << "compact_sprites=" << engine->config->graphics.CompactSprites.value()
               << "\ncompress_world_textures=" << engine->config->graphics.CompressWorldTextures.value()
               << "\nworld_texture_mipmaps=" << engine->config->graphics.WorldMipmaps.value()
               << "\nworld_texture_anisotropy=" << engine->config->graphics.WorldTextureAnisotropy.value()
               << "\nworld_texture_scale=" << engine->config->graphics.WorldTextureScale.value() << "\n";
    });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([&] {
        pParty->pos = originalPos;
        *gameTimer = originalGameTimer;
        *animTimer = originalAnimTimer;
        if (query) glDeleteQueries(1, &query);
    }));
    const float angle = pParty->_viewYaw * (2.0f * std::numbers::pi_v<float> / 2048.0f);
    const Vec3f forward(std::cos(angle), std::sin(angle), 0);
    const Vec3f right(std::sin(angle), -std::cos(angle), 0);
    for (int round = 0; round < (fixedProfile ? 1 : 10); round++) {
        for (int order = 0; order < (fixedProfile ? 1 : 2); order++) {
            const std::string_view profile = fixedProfile ? fixedProfile : (((round + order) % 2) ? "aniso16" : "full");
            game.runGameRoutine([&] { applyCeilingCaptureFilter(profile, generatedWorld); });
            if (::testing::Test::HasFatalFailure())
                return;
            for (std::string_view path : {"lateral", "forward"}) {
                if (fixedProfile) {
                    const auto warmUntil = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                    do {
                        game.runGameRoutine([&] {
                            pParty->pos = originalPos;
                            gameTimer->restorePausedSimulationTime(originalGameTimer.time());
                            animTimer->restorePausedSimulationTime(originalAnimTimer.time());
                            render->ClearTarget(Color(0, 0, 0));
                            engine->drawWorld();
                            engine->drawHUD();
                            render->flushAndScale();
                            engine->drawOverlay();
                            glFinish();
                            ASSERT_EQ(glGetError(), GL_NO_ERROR);
                            ASSERT_FALSE(window->isVisible());
                        });
                        if (::testing::Test::HasFatalFailure())
                            return;
                    } while (std::chrono::steady_clock::now() < warmUntil);
                }
                // Warm the selected sampler and path before each measured block.
                for (int i = fixedProfile ? -96 : -24; i < 96; i++) {
                    double submitMs = 0, synchronizedMs = 0, gpuMs = -1;
                    const float phase = 2.0f * std::numbers::pi_v<float> * std::max(i, 0) / 95.0f;
                    const Vec3f offset = path == "lateral" ? right * (24.0f * std::sin(phase)) :
                        forward * (48.0f * (1.0f - std::cos(phase)));
                    game.runGameRoutine([&] {
                        pParty->pos = originalPos + offset;
                        gameTimer->restorePausedSimulationTime(originalGameTimer.time());
                        animTimer->restorePausedSimulationTime(originalAnimTimer.time());
                        glFinish();
                        const auto begin = std::chrono::steady_clock::now();
                        if (query) glBeginQuery(GL_TIME_ELAPSED, query);
                        render->ClearTarget(Color(0, 0, 0));
                        engine->drawWorld();
                        engine->drawHUD();
                        render->flushAndScale();
                        engine->drawOverlay();
                        if (query) glEndQuery(GL_TIME_ELAPSED);
                        const auto submitted = std::chrono::steady_clock::now();
                        glFinish();
                        const auto finished = std::chrono::steady_clock::now();
                        submitMs = std::chrono::duration<double, std::milli>(submitted - begin).count();
                        synchronizedMs = std::chrono::duration<double, std::milli>(finished - begin).count();
                        if (query) {
                            GLuint64 elapsed = 0;
                            glGetQueryObjectui64v(query, GL_QUERY_RESULT, &elapsed);
                            gpuMs = elapsed / 1e6;
                        }
                        ASSERT_EQ(glGetError(), GL_NO_ERROR);
                        ASSERT_FALSE(window->isVisible());
                        if (fixedProfile && i >= 0)
                            poses << fmt::format("{},{},{:.9g},{:.9g},{:.9g},{},{},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g}\n",
                                path, i, pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, pParty->_viewPitch,
                                pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z,
                                pCamera3D->fov_y_deg, pCamera3D->aspect, pCamera3D->GetNearClip(), pCamera3D->GetFarClip());
                    });
                    if (::testing::Test::HasFatalFailure())
                        return;
                    if (i >= 0)
                        output << fmt::format("{},{},{},{},{},{:.9g},{:.9g},{:.9g}\n",
                            round, order, profile, path, i, submitMs, synchronizedMs, gpuMs);
                }
            }
        }
    }
    output.close();
    ASSERT_TRUE(output.good());
    if (fixedProfile) {
        poses.close();
        ASSERT_TRUE(poses.good());
    }
}

GAME_TEST(MM6OffscreenFrame, DISABLED_MapCapture) {
    // Progress capture of any MM6 map from its first shipped entrance, for enroth-capture. MM6_OFFSCREEN_CAPTURE_MAP is
    // a map file name or an index into the map table that wraps around, MM6_OFFSCREEN_CAPTURE_PATH the PNG to write.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    // Choose the renderer profile before loading any map textures. Without MM6_HD_RENDERING_CAPTURE the capture keeps
    // its legacy baseline, the documented opt-out profile. With it the shipped defaults apply, anisotropy included,
    // and "sharp" turns mipmaps (and so anisotropy) off. MM6_WORLD_FILTER_CAPTURE profiles still override the sampler
    // after the first draw.
    const char *hdMode = std::getenv("MM6_HD_RENDERING_CAPTURE");
    bool hd = hdMode != nullptr;
    if (!hd)
        applyLegacyRendererSettings(*engine->config);
    else
        engine->config->graphics.WorldMipmaps.setValue(std::string_view(hdMode) != "sharp");
    if (const char *compact = std::getenv("MM6_CAPTURE_COMPACT_SPRITES")) {
        ASSERT_TRUE(std::string_view(compact) == "0" || std::string_view(compact) == "1");
        engine->config->graphics.CompactSprites.setValue(std::string_view(compact) == "1");
    }
    // Sprites cached by earlier routines in this process used the previous storage mode.
    game.runGameRoutine([] { releaseCachedSpritesForTest(); });

    const char *capturePath = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    const char *mapValue = std::getenv("MM6_OFFSCREEN_CAPTURE_MAP");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_NE(mapValue, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    std::vector<MapId> maps;
    for (MapId id : pMapTable->pInfos.indices())
        if (isMapOutdoor(GameTitle::MM6, id) || isMapIndoor(GameTitle::MM6, id))
            maps.push_back(id);
    const MapId map = offscreenCaptureMap(mapValue, maps);
    ASSERT_NE(map, MAP_INVALID) << mapValue;
    const std::string fileName = pMapTable->pInfos[map].fileName;
    fmt::print("offscreen capture map: {}\n", fileName);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    if (map != engine->_currentLoadedMapId)
        enterMapAtFirstShippedEntrance(game, map);
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_FALSE(window->isVisible());

    if (const char *pose = std::getenv("MM6_CAPTURE_POSE")) {
        Vec3f pos;
        int yaw = 0, pitch = 0;
        std::istringstream input(pose);
        ASSERT_TRUE(static_cast<bool>(input >> pos.x >> pos.y >> pos.z >> yaw >> pitch));
        game.runGameRoutine([&] {
            pParty->pos = pos;
            pParty->_viewYaw = yaw;
            pParty->_viewPitch = pitch;
        });
    }
    if (const char *material = std::getenv("MM6_CAPTURE_UV_MATERIAL")) {
        game.runGameRoutine([&] {
            auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
            int changed = 0;
            for (BLVFace &face : faces) {
                if (face.isPortal() || !face.GetTexture() || face.GetTexture()->name() != material)
                    continue;
                const Sizei size = face.GetTexture()->size();
                ASSERT_TRUE(size == Sizei(512, 512) || size == Sizei(512, 256));
                auto scale = [&](std::vector<int16_t> &uv, int delta, int period) {
                    if (uv.empty()) return;
                    const auto [min, max] = std::minmax_element(uv.begin(), uv.end());
                    const int shift = static_cast<int>(std::round((4.0 * (*min + *max) / 2 + 3 * delta) / period)) * period;
                    for (int16_t &value : uv) {
                        const int scaled = 4 * value + 3 * delta - shift;
                        ASSERT_GE(scaled, -32768);
                        ASSERT_LE(scaled, 32767);
                        value = scaled;
                    }
                };
                scale(face.textureUs, face.textureDeltaU, size.w);
                scale(face.textureVs, face.textureDeltaV, size.h);
                changed++;
            }
            ASSERT_GT(changed, 0);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                render->ReleaseBSP();
            } else {
                render->ReleaseTerrain();
            }
            fmt::print("capture-only 4x UV material: {} faces\n", changed);
        });
        if (::testing::Test::HasFatalFailure())
            return;
    }
    if (const char *hour = std::getenv("MM6_CAPTURE_HOUR")) {
        const int value = std::stoi(hour);
        ASSERT_GE(value, 0);
        ASSERT_LT(value, 24);
        game.runGameRoutine([&] {
            pParty->playing_time = Time::fromDays(pParty->playing_time.toDays()) + Duration::fromHours(value);
            pParty->uCurrentHour = value;
            pParty->uCurrentMinute = 0;
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
                pOutdoor->UpdateSunlightVectors();
        });
    }
    RgbaImage frame = drawOffscreenGameFrame(game);
    if (const char *manifest = std::getenv("MM6_CAPTURE_MATERIALS")) {
        ASSERT_EQ(std::string_view(manifest), "1");
        game.runGameRoutine([&] {
            const auto root = std::filesystem::path(capturePath).parent_path();
            std::ofstream materials(root / "materials.csv");
            materials << "face,texture,width,height,nx,ny,nz,x1,x2,y1,y2,z1,z2\n";
            const auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
            for (const BLVFace &face : faces) {
                if (face.isPortal() || !face.GetTexture())
                    continue;
                const auto &b = face.boundingBox;
                const auto &n = face.facePlane.normal;
                materials << fmt::format("{},{},{},{},{},{},{},{},{},{},{},{},{}\n", face.faceId,
                    face.GetTexture()->name(), face.GetTexture()->width(), face.GetTexture()->height(),
                    n.x, n.y, n.z, b.x1, b.x2, b.y1, b.y2, b.z1, b.z2);
            }
            std::ofstream pose(root / "pose.txt");
            pose << fmt::format("{} {} {} {} {}\n", pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, pParty->_viewPitch);
            std::ofstream actors(root / "scene-actors.csv");
            actors << "slot,monster_id,info_id,animation\n";
            for (size_t i = 0; i < pActors.size(); i++)
                actors << fmt::format("{},{},{},{}\n", i, std::to_underlying(pActors[i].monsterId),
                    std::to_underlying(pActors[i].monsterInfo.id), std::to_underlying(pActors[i].currentActionAnimation));
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                std::map<std::string, int> counts;
                for (int y = 0; y < 127; y++)
                    for (int x = 0; x < 127; x++)
                        counts[pOutdoor->pTerrain.tileDataByGrid({x, y}).textureName]++;
                std::ofstream terrain(root / "terrain.csv");
                terrain << "texture,tiles\n";
                for (const auto &[name, count] : counts)
                    terrain << name << "," << count << "\n";
            }
        });
    }
    if (const char *profile = std::getenv("MM6_CEILING_FILTER_CAPTURE")) {
        game.runGameRoutine([&] { applyCeilingCaptureFilter(profile); });
        if (::testing::Test::HasFatalFailure())
            return;
        frame = drawOffscreenGameFrame(game);
    }
    if (const char *profile = std::getenv("MM6_WORLD_FILTER_CAPTURE")) {
        game.runGameRoutine([&] { applyCeilingCaptureFilter(profile, true); });
        if (::testing::Test::HasFatalFailure())
            return;
        frame = drawOffscreenGameFrame(game);
    }
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    if (const char *validate = std::getenv("MM6_CAPTURE_VALIDATE_BSP")) {
        ASSERT_EQ(std::string_view(validate), "1");
        ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
        game.runGameRoutine([&] {
            auto *gl = dynamic_cast<OpenGLRenderer *>(render);
            ASSERT_NE(gl, nullptr);
            const auto textures = gl->indoorTextureArraysForTest();
            GLint active = 0, original = 0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &original);
            MM_AT_SCOPE_EXIT(glBindTexture(GL_TEXTURE_2D_ARRAY, original); glActiveTexture(active));
            std::ofstream assignments(std::filesystem::path(capturePath).parent_path() / "indoor-layout.csv");
            assignments << "face,texture,unit,layer,width,height,layers\n";
            int checked = 0;
            for (const BLVFace &face : pIndoor->faces) {
                if (face.isPortal() || face.Invisible() || !face.GetTexture())
                    continue;
                ASSERT_LT(face.texunit, textures.size());
                ASSERT_NE(textures[face.texunit], 0);
                glBindTexture(GL_TEXTURE_2D_ARRAY, textures[face.texunit]);
                GLint width = 0, height = 0, layers = 0;
                glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &width);
                glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
                glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
                ASSERT_EQ(width, face.GetTexture()->width());
                ASSERT_EQ(height, face.GetTexture()->height());
                ASSERT_LT(face.texlayer, layers);
                assignments << fmt::format("{},{},{},{},{},{},{}\n", &face - pIndoor->faces.data(), face.GetTexture()->name(),
                    face.texunit, face.texlayer, width, height, layers);
                checked++;
            }
            ASSERT_GT(checked, 0);
            ASSERT_TRUE(assignments.good());
            ASSERT_EQ(glGetError(), GL_NO_ERROR);
        });
        if (::testing::Test::HasFatalFailure())
            return;
    }
    if (const char *expected = std::getenv("MM6_CAPTURE_TERRAIN_WIDTH")) {
        const int expectedWidth = std::stoi(expected);
        ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
        game.runGameRoutine([&] {
            auto *gl = dynamic_cast<OpenGLRenderer *>(render);
            ASSERT_NE(gl, nullptr);
            GLint active = 0, original = 0;
            glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &original);
            MM_AT_SCOPE_EXIT(glBindTexture(GL_TEXTURE_2D_ARRAY, original); glActiveTexture(active));
            std::ofstream layout(std::filesystem::path(capturePath).parent_path() / "terrain-layout.csv");
            layout << "unit,width,layers,first,count\n";
            int vertices = 0;
            bool found = false;
            int unit = 0;
            for (const auto &batch : gl->terrainBatchesForTest()) {
                const auto [width, first, count, texture] = batch;
                if (texture) {
                    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
                    GLint actualWidth = 0, height = 0, layers = 0;
                    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &actualWidth);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &height);
                    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
                    ASSERT_EQ(actualWidth, width);
                    ASSERT_EQ(height, width);
                    ASSERT_GT(layers, 0);
                    if (unit > 0 && width == expectedWidth)
                        found = true;
                    layout << fmt::format("{},{},{},{},{}\n", unit, width, layers, first, count);
                    if (count) {
                        ASSERT_EQ(first, vertices);
                        vertices += count;
                    }
                }
                unit++;
            }
            ASSERT_TRUE(found) << "Requested land resolution absent from GPU arrays";
            if (vertices)
                ASSERT_EQ(vertices, 127 * 127 * 6);
            ASSERT_EQ(glGetError(), GL_NO_ERROR);
        });
        if (::testing::Test::HasFatalFailure())
            return;
    }
    writeOffscreenCapture(capturePath, frame);
    if (const char *motion = std::getenv("MM6_CEILING_MOTION_CAPTURE")) {
        ASSERT_EQ(std::string_view(motion), "1");
        ASSERT_NE(std::getenv("MM6_CEILING_FILTER_CAPTURE"), nullptr);
        ASSERT_EQ(fileName, "d07.blv");
        captureCeilingMotion(game, capturePath);
    }
    if (const char *motion = std::getenv("MM6_WORLD_MOTION_CAPTURE")) {
        ASSERT_EQ(std::string_view(motion), "1");
        ASSERT_NE(std::getenv("MM6_WORLD_FILTER_CAPTURE"), nullptr);
        captureCeilingMotion(game, capturePath);
    }
    if (const char *benchmark = std::getenv("MM6_FILTER_BENCHMARK")) {
        ASSERT_EQ(std::string_view(benchmark), "1");
        benchmarkCeilingFiltering(game, capturePath, std::getenv("MM6_WORLD_FILTER_CAPTURE") != nullptr);
    }
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuWorldTextureState) {
    // Exact sampler and storage state of every world array on the first outdoor map (mixed-size terrain batches and
    // buildings) and on an expanded-batch dungeon, under the default, a lower anisotropy request and the legacy
    // opt-out, each rebuilt through a real draw. Hidden OpenGL window, see docs/renderer-settings.md.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    game.runGameRoutine([] { checkIndexedSpriteGpuStorageForTest(); });
    if (::testing::Test::HasFatalFailure())
        return;

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    checkWorldTextureProfilesForTest(game, true);
    if (::testing::Test::HasFatalFailure())
        return;

    enterMapAtFirstShippedEntrance(game, pMapTable->GetMapInfo("d07.blv"));
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    checkWorldTextureProfilesForTest(game, false);
    ASSERT_FALSE(window->isVisible());
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuTerrainEdgeBloodsplat) {
    // Blood on the south-east corner tile of an outdoor map read terrain tiles past the 127x127 grid.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);

    const Pointi corner(126, 126);
    const Vec2i cornerMin = gridToWorld({corner.x, corner.y + 1});
    const Vec2i cornerMax = gridToWorld({corner.x + 1, corner.y});
    const Vec2i mapMin = gridToWorld({0, 127});
    const Vec2i mapMax = gridToWorld({127, 0});
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] { engine->decal_builder->Reset(false); }));
    game.runGameRoutine([&] {
        ASSERT_TRUE(pOutdoor->pTerrain.containsGrid(corner));
        ASSERT_FALSE(pOutdoor->pTerrain.containsGrid({corner.x + 1, corner.y}));
        ASSERT_FALSE(pOutdoor->pTerrain.containsGrid({corner.x, corner.y + 1}));
        Vec3f pos((cornerMin.x + cornerMax.x) / 2, (cornerMin.y + cornerMax.y) / 2, 0);
        ASSERT_EQ(worldToGrid(pos), corner);
        pos.z = pOutdoor->pTerrain.heightByPos(pos) + 30; // Where a monster dying there leaves its blood.
        engine->decal_builder->Reset(false);
        engine->decal_builder->AddBloodsplat(pos, colorTable.Red, 300); // Covers row and column 127, which have no tiles.
    });
    if (::testing::Test::HasFatalFailure())
        return;

    drawOffscreenGameFrame(game);
    game.runGameRoutine([&] {
        const DecalBuilder &decals = *engine->decal_builder;
        ASSERT_GT(decals.DecalsCount, 0u);
        int onCorner = 0;
        for (unsigned i = 0; i < decals.DecalsCount; i++) {
            const Decal &decal = decals.Decals[i];
            bool inCorner = decal.uNumVertices >= 3;
            for (int v = 0; v < decal.uNumVertices; v++) {
                const Vec3f &p = decal.pVertices[v].vWorldPosition;
                EXPECT_GE(p.x, mapMin.x - 1.0f) << i;
                EXPECT_LE(p.x, mapMax.x + 1.0f) << i;
                EXPECT_GE(p.y, mapMin.y - 1.0f) << i;
                EXPECT_LE(p.y, mapMax.y + 1.0f) << i;
                inCorner = inCorner && p.x >= cornerMin.x - 1.0f && p.x <= cornerMax.x + 1.0f &&
                           p.y >= cornerMin.y - 1.0f && p.y <= cornerMax.y + 1.0f;
            }
            onCorner += inCorner;
        }
        EXPECT_GT(onCorner, 0);
    });
    ASSERT_FALSE(window->isVisible());
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuEveryOutdoorMapModelFacesSampleTheirBitmaps) {
    // Outdoor model faces drew the water texture once a map's model bitmap sizes outnumbered the renderer's arrays.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    auto *gl = dynamic_cast<OpenGLRenderer *>(render);
    ASSERT_NE(gl, nullptr);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    applyLegacyRendererSettings(*engine->config); // Uncompressed arrays, read back exactly.
    MM_AT_SCOPE_EXIT(restoreDefaultRendererProfile(game));

    int outdoorMaps = 0;
    int faces = 0;
    for (MapId map : pMapTable->pInfos.indices()) {
        if (!isMapOutdoor(GameTitle::MM6, map))
            continue;
        const std::string &fileName = pMapTable->pInfos[map].fileName;
        if (map != engine->_currentLoadedMapId)
            enterMapAtFirstShippedEntrance(game, map);
        if (::testing::Test::HasFatalFailure())
            return;
        game.runGameRoutine([] { render->ReleaseTerrain(); });
        drawOffscreenGameFrame(game);
        game.runGameRoutine([&] {
            const OutdoorModelFaceLayersForTest layers = checkOutdoorModelFaceLayersForTest(*gl, fileName);
            EXPECT_EQ(layers.checked, layers.eligible) << fileName; // A rebuild assigns every textured face a layer.
            faces += layers.checked;
        });
        ++outdoorMaps;
    }
    EXPECT_EQ(outdoorMaps, 15);
    EXPECT_GT(faces, 0);
    ASSERT_FALSE(window->isVisible());
}

GAME_TEST(MM6HdRendering, DISABLED_RealGpuRetexturedOutdoorFacesSampleTheirBitmaps) {
    // Outdoor model faces retextured after the first draw looked their bitmap up among the dungeon arrays and drew water.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    auto *gl = dynamic_cast<OpenGLRenderer *>(render);
    ASSERT_NE(gl, nullptr);

    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    applyLegacyRendererSettings(*engine->config); // Uncompressed arrays, read back exactly.
    MM_AT_SCOPE_EXIT(restoreDefaultRendererProfile(game));
    game.runGameRoutine([] { render->ReleaseTerrain(); });
    drawOffscreenGameFrame(game);

    // The next draw resolves the layer SetTexture clears only on the faces it draws.
    std::vector<int> retextured;
    game.runGameRoutine([&] {
        for (const BSPModel &model : pOutdoor->pBModels) {
            for (int faceId : model.faces) {
                BLVFace &face = pOutdoor->faces[faceId];
                if (face.Invisible() || !face.GetTexture() || face.IsAnimated())
                    continue;
                const std::string name = face.GetTexture()->name();
                face.SetTexture(name);
                EXPECT_EQ(face.texlayer, -1) << faceId;
                retextured.push_back(faceId);
            }
        }
    });
    ASSERT_FALSE(retextured.empty());
    drawOffscreenGameFrame(game);

    int drawnFaceId = -1;
    game.runGameRoutine([&] {
        int drawn = 0;
        for (int faceId : retextured) {
            const BLVFace &face = pOutdoor->faces[faceId];
            if (face.texlayer == -1)
                continue;
            drawn++;
            if (drawnFaceId < 0 && !ascii::noCaseEquals(face.GetTexture()->name(), "wtrtyl"))
                drawnFaceId = faceId;
        }
        EXPECT_GT(drawn, 0);
        checkOutdoorModelFaceLayersForTest(*gl, "retextured with their own bitmaps");
    });
    ASSERT_GE(drawnFaceId, 0);

    // A bitmap that no outdoor model face of the map uses has no array layer yet.
    std::string replacement;
    game.runGameRoutine([&] {
        std::set<std::string> used;
        for (const BLVFace &face : pOutdoor->faces)
            if (face.GetTexture())
                for (GraphicsImage *frame : outdoorFaceBitmapsForTest(face))
                    used.insert(ascii::toLower(frame->name()));
        std::vector<std::string> candidates;
        if (pOutdoor->sky_texture)
            candidates.push_back(pOutdoor->sky_texture->name());
        for (int y = 0; y < 127; y++)
            for (int x = 0; x < 127; x++)
                candidates.push_back(pOutdoor->pTerrain.tileDataByGrid({x, y}).textureName);
        for (const std::string &name : candidates) {
            if (!name.empty() && !ascii::noCaseEquals(name, "wtrtyl") && !used.contains(ascii::toLower(name)) &&
                engine->resources()->bitmapSize(name) != Sizei()) {
                replacement = name;
                break;
            }
        }
    });
    ASSERT_FALSE(replacement.empty());

    game.runGameRoutine([&] { pOutdoor->faces[drawnFaceId].SetTexture(replacement); });
    drawOffscreenGameFrame(game);
    game.runGameRoutine([&] {
        const BLVFace &face = pOutdoor->faces[drawnFaceId];
        ASSERT_NE(face.texlayer, -1); // Same view, so the face is drawn again.
        EXPECT_TRUE(ascii::noCaseEquals(face.GetTexture()->name(), replacement)) << face.GetTexture()->name();
        checkOutdoorModelFaceLayersForTest(*gl, fmt::format("face {} retextured with {}", drawnFaceId, replacement));
    });
    ASSERT_FALSE(window->isVisible());
}

GAME_TEST(MM6OutdoorSky, FirstVisitSky) {
    // MM6 outdoor maps drew the missing-texture sign across the whole sky.
    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    int outdoorMaps = 0;
    for (MapId map : pMapTable->pInfos.indices()) {
        if (!isMapOutdoor(GameTitle::MM6, map))
            continue;
        const std::string &fileName = pMapTable->pInfos[map].fileName;
        if (map != engine->_currentLoadedMapId)
            enterMapAtFirstShippedEntrance(game, map);
        if (::testing::Test::HasFatalFailure())
            return;
        ASSERT_NE(pOutdoor->sky_texture, nullptr) << fileName;
        EXPECT_EQ(pOutdoor->sky_texture->name(), "sky01") << fileName;
        EXPECT_NE(engine->resources()->bitmapSize(pOutdoor->sky_texture->name()), Sizei()) << fileName; // A missing bitmap draws as the placeholder.
        ++outdoorMaps;
    }
    EXPECT_EQ(outdoorMaps, 15);
}

GAME_TEST(MM6IndoorLight, D02FacesUseTheirSectorLevelAndWallLightsReach) {
    // MM6 dungeons drew nearly black. Every face took the darkest sector level of the whole map, and wall lights
    // loaded with no radius.
    enterFirstMapFromNewGame(game);
    if (::testing::Test::HasFatalFailure())
        return;
    enterMapAtFirstShippedEntrance(game, pMapTable->GetMapInfo("d02.blv"));
    if (::testing::Test::HasFatalFailure())
        return;

    const int sectorId = pIndoor->GetSector(pParty->pos);
    const BLVSector &sector = pIndoor->sectors[sectorId];
    int roomFaces = 0;
    for (uint16_t faceId : sector.faceIds) {
        if (pIndoor->faces[faceId].sectorId != sectorId)
            continue; // A room also lists faces that belong to its neighbours.
        EXPECT_EQ(mm6IndoorFaceDimLevel(pIndoor->faces[faceId]), 25);
        ++roomFaces;
    }
    EXPECT_GT(roomFaces, 0);

    const std::vector<const BLVLight *> lights = litSectorLights(std::array{sectorId});
    ASSERT_EQ(lights.size(), 1u);
    EXPECT_EQ(lights[0]->uRadius, 384);
    const Vec3f at = lights[0]->vPosition;
    EXPECT_EQ(GetLightLevelAtPoint(sector.minAmbientLightLevel, sectorId, at.x, at.y, at.z), 0); // The party light doesn't reach here.
}
