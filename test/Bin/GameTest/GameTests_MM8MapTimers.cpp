#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8MapTimerRules.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8DateSchedule.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIRest.h"
#include "Library/Lod/LodReader.h"
#include "Utility/ScopeGuard.h"

namespace map_timer_test {

// Explicit native-clock, EVT and MapExtra fixtures. They establish registration/dispatch/owner contracts,
// not natural acquisition, long play or an authored map's progression. No RNG or actor edits are used.
constexpr int64_t day = 368640;
constexpr int64_t week = 2580480;
constexpr int64_t month = 10321920;
constexpr int64_t year = 123863040;
constexpr int64_t poll = 128; // Native30 game seconds, independently of the production period helper.

static mm8::MapTimerTail &tail() {
    return uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->mm8MapTimerTail : pOutdoor->mm8MapTimerTail;
}

static Time &visit() {
    return uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;
}

static void putWord(mm8::MapTimerTail *bytes, int kind, uint32_t value) {
    for (int byte = 0; byte < 4; ++byte)
        (*bytes)[8 + kind * 4 + byte] = static_cast<uint8_t>(value >> (byte * 8));
}

static mm8::MapTimerTail seededTail(int64_t reference) {
    mm8::MapTimerTail bytes{};
    for (int index = 0; index < 8; ++index)
        bytes[index] = static_cast<uint8_t>(0xA1 + index); // Opaque Bits/Ceiling prefix is never normalized.
    const std::array<int64_t, 4> periods = {year, month, week, day};
    for (int kind = 0; kind < 4; ++kind)
        putWord(&bytes, kind, static_cast<uint32_t>(reference - periods[kind]));
    return bytes;
}

static mm8::MapTimerTail visitedTail(uint32_t lastVisit) {
    mm8::MapTimerTail bytes = seededTail(0);
    for (int kind = 0; kind < 4; ++kind)
        putWord(&bytes, kind, lastVisit); // A word at the last visit is never stale, so validation keeps the whole tail.
    return bytes;
}

static std::string record(int event, int step, EvtOpcode opcode, std::initializer_list<int> payload) {
    std::string bytes;
    for (int value : {static_cast<int>(payload.size()) + 4, event & 255, event >> 8, step, static_cast<int>(std::to_underlying(opcode))})
        bytes.push_back(static_cast<char>(value));
    for (int value : payload)
        bytes.push_back(static_cast<char>(value));
    return bytes;
}

static std::string variable(int event, int step, EvtOpcode opcode, int index, int value) {
    const int native = 0x7D + index; // Native MM8 map variable0, not an MM7 class/party variable.
    return record(event, step, opcode, {native & 255, native >> 8, value & 255, (value >> 8) & 255,
                                      (value >> 16) & 255, (value >> 24) & 255});
}

static std::string comparison(int event, int step, int value, int target) {
    return record(event, step, EVENT_Compare, {0x7D, 0, value, 0, 0, 0, target});
}

static std::string timerHeader(int event, EvtOpcode opcode, int kind, int alternate = 0, int hour = 0) {
    return record(event, 0, opcode, {kind == 0, kind == 1, kind == 2, hour, 0, 0,
                                    alternate & 255, alternate >> 8, 0, 0});
}

static std::string counter(int event, EvtOpcode opcode, int kind, int alternate = 0, int hour = 0) {
    return timerHeader(event, opcode, kind, alternate, hour) + variable(event, 1, EVENT_Add, 2, 1) +
        record(event, 2, EVENT_Exit, {0});
}

// Each callback accepts exactly its predecessor's ordinal. Compare is native >=, so the two comparisons
// explicitly reject both a smaller and a larger marker. Generic event execution must not invalidate this bank.
static std::string ordered(int event, EvtOpcode opcode, int kind, int ordinal, int alternate = 0) {
    return timerHeader(event, opcode, kind, alternate) + comparison(event, 1, ordinal - 1, 3) +
        variable(event, 2, EVENT_Set, 1, 1) + comparison(event, 3, ordinal, 6) +
        variable(event, 4, EVENT_Set, 0, ordinal) + record(event, 5, EVENT_Exit, {0}) +
        variable(event, 6, EVENT_Set, 1, 1) + record(event, 7, EVENT_Exit, {0});
}

class ScopedBank {
 public:
    explicit ScopedBank(EngineController &game) : game(game), program(engine->_localEventMap), dates(snapshotMM8DateSchedule()),
        variables(engine->_persistentVariables), now(pParty->GetPlayingTime()), lastVisit(visit()), bytes(tail()),
        paused(gameTimer->isPaused()), fixed(engine->config->gameplay.FixMapTimers.value()) {}

    ~ScopedBank() {
        game.runGameRoutine([&] {
            onMapLeave();
            engine->_localEventMap = program;
            pParty->playing_time = now;
            visit() = lastVisit;
            tail() = bytes;
            engine->_persistentVariables = variables;
            engine->config->gameplay.FixMapTimers.setValue(fixed);
            restoreMM8DateSchedule(dates);
            onMapLoad(); // Restore the original source bank as well as its fields, never leave test callbacks registered.
            gameTimer->setPaused(paused);
        });
    }

    void install(std::string source, int64_t last, int64_t current, const mm8::MapTimerTail &raw, bool fix = true) {
        game.runGameRoutine([&] {
            onMapLeave();
            engine->config->gameplay.FixMapTimers.setValue(fix);
            resetMM8DateSchedule();
            engine->_localEventMap = EvtProgram::load(Blob::fromString(std::move(source)), GameTitle::MM8);
            pParty->playing_time = Time::fromTicks(current);
            visit() = Time::fromTicks(last);
            tail() = raw;
            engine->_persistentVariables.mapVars.fill(0);
            gameTimer->setPaused(false);
            onMapLoad();
        });
    }

    void at(int64_t current) {
        game.runGameRoutine([&] { pParty->playing_time = Time::fromTicks(current); onTimer(); });
    }

 private:
    EngineController &game;
    EvtProgram program;
    MM8DateSchedule dates;
    PersistentVariables variables;
    Time now;
    Time lastVisit;
    mm8::MapTimerTail bytes;
    bool paused;
    bool fixed;
};

static void placeClock(EngineController &game, int64_t ticks) {
    // Declared clock fixture. A frame polls timers before it advances party time, so the next tick polls here.
    game.runGameRoutine([&] { pParty->playing_time = Time::fromTicks(ticks); });
}

static mm8::MapTimerTail parkedOutdoorTail(std::string_view name) {
    const auto &games = engine->_mm8SessionResources->view().originalGames;
    OutdoorLocation_MM8 base;
    decodeMM8OutdoorBase(games.read(name), &base);
    OutdoorDelta_MM8 delta;
    std::string deltaName(name);
    deltaName.replace(deltaName.size() - 3, 3, "ddm");
    decodeMM8OutdoorDelta(pMapDeltas.at(deltaName), base, &delta);
    mm8::MapTimerTail result{};
    for (size_t index = 0; index < result.size(); ++index)
        result[index] = static_cast<uint8_t>(delta.weather.field_2F4[index]);
    return result;
}

static void waitInRestScreen(EngineController &game, std::initializer_list<Pointi> buttons) {
    // Opens the rest screen, waits through each wait button in turn and closes the screen.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (Pointi button : buttons) {
        game.pressAndReleaseButton(BUTTON_LEFT, button);
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(); // The clock runs again on this frame, so a due timer can already have opened a dialogue.
    ASSERT_NE(current_screen_type, SCREEN_REST);
}

static void answerIslandGreeting(EngineController &game) {
    // Gives the island's timers a poll, and closes the greeting if one opened.
    for (int frame = 0; frame < 20 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
        game.tick(); // Timers are polled every thirty game seconds.
    if (current_screen_type != SCREEN_NPC_DIALOGUE)
        return;
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 4 && current_screen_type != SCREEN_GAME; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

} // namespace map_timer_test

GAME_TEST(MM8MapTimers, FirstVisitLongTimerFiresOnceAndRetainsTheOpaquePrefix) {
    createClassProfileHero(game);
    map_timer_test::ScopedBank bank(game);
    constexpr int64_t now = 1000000;
    const auto raw = map_timer_test::seededTail(2 * map_timer_test::year);
    bank.install(map_timer_test::counter(500, EVENT_OnLongTimer, 3), 0, now, raw);
    auto expected = raw;
    std::fill(expected.begin() + 8, expected.end(), 0);
    EXPECT_EQ(map_timer_test::tail(), expected); // Validation clears words on first visit, never Bits/Ceiling.
    bank.at(now + map_timer_test::poll);
    map_timer_test::putWord(&expected, 3, static_cast<uint32_t>(now + map_timer_test::poll));
    EXPECT_EQ(map_timer_test::tail(), expected);
    EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1);
    bank.at(now + 2 * map_timer_test::poll);
    EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1);
    EXPECT_EQ(map_timer_test::tail(), expected);
}

GAME_TEST(MM8MapTimers, RetainedLongDeadlineDoesNotSlideOnRegistrationAndFiresAtEquality) {
    createClassProfileHero(game);
    map_timer_test::ScopedBank bank(game);
    constexpr int64_t deadline = 2 * map_timer_test::year + 1000;
    auto raw = map_timer_test::seededTail(deadline);
    bank.install(map_timer_test::counter(500, EVENT_OnLongTimer, 3), deadline - 1000, deadline - 4 * map_timer_test::poll, raw);
    EXPECT_EQ(map_timer_test::tail(), raw);
    bank.at(deadline - map_timer_test::poll);
    EXPECT_EQ(engine->_persistentVariables.mapVars[2], 0);
    bank.at(deadline);
    map_timer_test::putWord(&raw, 3, static_cast<uint32_t>(deadline));
    EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1);
    EXPECT_EQ(map_timer_test::tail(), raw);
    bank.at(deadline + map_timer_test::poll);
    EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1);
}

GAME_TEST(MM8MapTimers, StrictlyOverdueLongAlarmSkipsCatchupButEqualAdvancedAlarmCanFireNextPoll) {
    createClassProfileHero(game);
    map_timer_test::ScopedBank bank(game);
    constexpr int64_t deadline = 2 * map_timer_test::year + 1000;
    const auto raw = map_timer_test::seededTail(deadline);
    for (int64_t late : {map_timer_test::day, map_timer_test::day + map_timer_test::poll}) {
        SCOPED_TRACE(late);
        bank.install(map_timer_test::counter(500, EVENT_OnLongTimer, 3), deadline - 1000, deadline - 4 * map_timer_test::poll, raw);
        bank.at(deadline + late);
        EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1);
        auto expected = raw;
        map_timer_test::putWord(&expected, 3, static_cast<uint32_t>(deadline + late));
        EXPECT_EQ(map_timer_test::tail(), expected);
        bank.at(deadline + late + map_timer_test::poll);
        // Official JAE retains advanced==now. Strictly overdue instead advances to now+period before dispatch.
        EXPECT_EQ(engine->_persistentVariables.mapVars[2], late == map_timer_test::day ? 2 : 1);
    }
}

GAME_TEST(MM8MapTimers, MixedKindsAndAlternateCallbacksDispatchInPhysicalSourceOrder) {
    createClassProfileHero(game);
    map_timer_test::ScopedBank bank(game);
    constexpr int64_t start = 2 * map_timer_test::year + 1000;
    const std::string source = map_timer_test::ordered(500, EVENT_OnLongTimer, 2, 1) +
        map_timer_test::ordered(100, EVENT_OnTimer, 3, 2) + map_timer_test::ordered(900, EVENT_OnTimer, 3, 3, 1) +
        map_timer_test::ordered(50, EVENT_OnLongTimer, 0, 4) + map_timer_test::ordered(800, EVENT_OnLongTimer, 1, 5) +
        map_timer_test::ordered(20, EVENT_OnLongTimer, 3, 6) + map_timer_test::ordered(700, EVENT_OnTimer, 0, 7);
    auto raw = map_timer_test::seededTail(start);
    bank.install(source, start - 1, start, raw);
    const int64_t now = start + map_timer_test::year + map_timer_test::poll;
    bank.at(now);
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 7);
    EXPECT_EQ(engine->_persistentVariables.mapVars[1], 0);
    for (int kind = 0; kind < 4; ++kind)
        map_timer_test::putWord(&raw, kind, static_cast<uint32_t>(now));
    EXPECT_EQ(map_timer_test::tail(), raw);
}

GAME_TEST(MM8MapTimers, DisabledCorrectionRetainsRawTailInBothMapOwners) {
    createClassProfileHero(game);
    for (bool indoor : {false, true}) {
        if (indoor)
            game.teleportTo(pMapTable->GetMapInfo("d05.blv"), Vec3f(-3008, -1696, 2464), 90);
        map_timer_test::ScopedBank bank(game);
        auto raw = map_timer_test::seededTail(2 * map_timer_test::year);
        map_timer_test::putWord(&raw, 0, UINT32_MAX);
        map_timer_test::putWord(&raw, 1, 0x80000000);
        bank.install(map_timer_test::counter(500, EVENT_OnLongTimer, 0), 0, 1000000, raw, false);
        EXPECT_EQ(map_timer_test::tail(), raw);
        bank.at(1000000 + map_timer_test::poll);
        EXPECT_EQ(engine->_persistentVariables.mapVars[2], 1); // Existing OFF behavior still dispatches.
        EXPECT_EQ(map_timer_test::tail(), raw); // Neither validation nor firing publishes corrected-policy words while OFF.
    }
}

GAME_TEST(MM8MapTimers, CallbackTransitionParksPublishedWordAndInvalidatesRemainingOldMapBank) {
    createClassProfileHero(game);
    ASSERT_TRUE(engine->config->gameplay.FixMapTimers.value());
    const MapId sourceMap = engine->_currentLoadedMapId;
    constexpr int64_t deadline = 2 * map_timer_test::year + 1000;
    const auto raw = map_timer_test::seededTail(deadline);
    // Declared source fixture. Its real MoveToMap callback parks the departure world synchronously.
    const auto longHeader = map_timer_test::timerHeader(500, EVENT_OnLongTimer, 3);
    EvtProgram program = EvtProgram::load(Blob::fromString(longHeader), GameTitle::MM8);
    EvtInstruction move(EVENT_MoveToMap);
    move.gameTitle = GameTitle::MM8;
    move.step = 1;
    move.str = "d05.blv";
    move.data.move_map_descr.x = -3008;
    move.data.move_map_descr.y = -1696;
    move.data.move_map_descr.z = 2464;
    move.data.move_map_descr.yaw = 512;
    program.add(500, move);
    EvtInstruction exit(EVENT_Exit);
    exit.gameTitle = GameTitle::MM8;
    exit.step = 2;
    program.add(500, exit);
    const auto second = EvtProgram::load(Blob::fromString(map_timer_test::counter(100, EVENT_OnLongTimer, 3)), GameTitle::MM8);
    for (const auto &instruction : second.function(100))
        program.add(100, instruction);
    game.runGameRoutine([&] {
        onMapLeave();
        resetMM8DateSchedule();
        engine->_localEventMap = program;
        pParty->playing_time = Time::fromTicks(deadline - 4 * map_timer_test::poll);
        pOutdoor->lastVisitTime = Time::fromTicks(deadline - 1000);
        pOutdoor->mm8MapTimerTail = raw;
        engine->_persistentVariables.mapVars[2] = 0;
        gameTimer->setPaused(false);
        onMapLoad();
        pParty->playing_time = Time::fromTicks(deadline);
        onTimer();
        ASSERT_TRUE(engine->_pendingTransition);
        ASSERT_EQ(engine->_pendingTransition->map(), pMapTable->GetMapInfo("d05.blv"));
        EXPECT_EQ(engine->_currentLoadedMapId, sourceMap);
        EXPECT_EQ(engine->_persistentVariables.mapVars[2], 0); // The second old-bank event must not run.
        auto expected = raw;
        map_timer_test::putWord(&expected, 3, static_cast<uint32_t>(deadline));
        EXPECT_EQ(map_timer_test::parkedOutdoorTail("out01.odm"), expected); // Capture inside callback observes prepublished word.
    });
    game.tick();
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    // Native destination timers replace the synthetic bank. The two-map fixture ends here; no old program restore
    // is applied to the destination, and the framework's next-test reset owns the completed map transition.
}

GAME_TEST(MM8MapTimers, OrdinaryLoopUsesNativeWeeklySetupAndConvertedAnnualRearmFromOneGame) {
    // Ordinary weekly timers missed the poll at their whole week, and annual long timers rearmed a few ticks early.
    createClassProfileHero(game);
    map_timer_test::ScopedBank bank(game);
    auto fixTape = tapes.config(engine->config->gameplay.FixMapTimers);
    auto counterTape = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[2]); });
    auto tailTape = tapes.custom([] { return map_timer_test::tail(); });

    const auto weeklyTail = map_timer_test::visitedTail(1);
    bank.install(map_timer_test::counter(500, EVENT_OnTimer, 2), 1, 2, weeklyTail);
    test.startTaping();
    game.tick(); // The poll guard skips the registration frame.
    map_timer_test::placeClock(game, map_timer_test::week); // Whole seconds drop the two registration ticks.
    game.tick();

    constexpr int64_t firstDeadline = 100 + map_timer_test::year;
    constexpr int64_t integerRearm = firstDeadline + map_timer_test::year;
    const auto annualTail = map_timer_test::visitedTail(100);
    bank.install(map_timer_test::counter(500, EVENT_OnLongTimer, 0), 100, 100, annualTail);
    game.tick();
    map_timer_test::placeClock(game, firstDeadline);
    game.tick();
    map_timer_test::placeClock(game, integerRearm);
    game.tick(); // A year converted through whole seconds ends a few ticks after this poll.
    game.tick(10); // The next poll comes thirty game seconds later.

    auto firstFiring = annualTail;
    map_timer_test::putWord(&firstFiring, 0, static_cast<uint32_t>(firstDeadline));
    auto secondFiring = annualTail;
    map_timer_test::putWord(&secondFiring, 0, static_cast<uint32_t>(integerRearm + map_timer_test::poll));
    EXPECT_EQ(fixTape, tape(true));
    EXPECT_EQ(counterTape, tape(0, 1, 0, 1, 2));
    EXPECT_EQ(tailTape, tape(weeklyTail, annualTail, firstFiring, secondFiring)); // The ordinary weekly timer owns no word.
}

GAME_TEST(MM8MapTimers, IslandGreetingWaitsForTheNextTenOClockAfterATempleTrip) {
    // Dagger Wound's greeting is a daily timer at 10:00. A party that spends 10:00 in the Abandoned Temple hears it at
    // the next 10:00 on the island. With the timer fix off the island greets it as soon as it comes back.
    const bool fix = engine->config->gameplay.FixMapTimers.value();
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->gameplay.FixMapTimers.setValue(fix);
        engine->config->debug.NoActors.setValue(noActors);
    });
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const QuestBit greeted = static_cast<QuestBit>(232);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        engine->config->gameplay.FixMapTimers.setValue(true); // Off, a first visit's daily alarm is due at 09:00.
        createClassProfileHero(game);
        engine->config->debug.NoActors.setValue(true);
        engine->config->gameplay.FixMapTimers.setValue(fixed); // Read when a map registers its timers.
        ASSERT_EQ(engine->_currentLoadedMapId, island);
        ASSERT_FALSE(pParty->_questBits[greeted]);
        auto map = tapes.map();
        auto bit = tapes.questBit(greeted);
        auto greeting = tapes.custom([] {
            if (current_screen_type != SCREEN_NPC_DIALOGUE || speakingNpcId != 31)
                return std::optional<int64_t>();
            return std::optional<int64_t>(pParty->GetPlayingTime().toHours());
        });
        test.startTaping();
        travel(game, 501); // The temple entrance on the island. The temple's priest greets the party.
        ASSERT_EQ(engine->_currentLoadedMapId, temple);
        map_timer_test::waitInRestScreen(game, {{190, 287}}); // Wait 1 hour, through 10:00.
        travel(game, 501); // The temple's exit back to the island.
        ASSERT_EQ(engine->_currentLoadedMapId, island);
        map_timer_test::answerIslandGreeting(game);
        // Wait until dawn, then five hours to 10:00 on the next day.
        map_timer_test::waitInRestScreen(game, {{190, 255}, {190, 287}, {190, 287}, {190, 287}, {190, 287}, {190, 287}});
        map_timer_test::answerIslandGreeting(game);
        test.stopTaping();
        EXPECT_EQ(map, tape(island, temple, island));
        EXPECT_EQ(bit, tape(false, true));
        EXPECT_EQ(greeting, tape<std::optional<int64_t>>(std::nullopt, fixed ? 34 : 10, std::nullopt));
    }
}

GAME_TEST(MM8MapTimers, TempleOfTheSunCountsItsFiveMinutesFromEachEntry) {
    // The Temple of the Sun turns on a party carrying the Nightshade Brazier five game minutes after the party walks
    // in. Minutes counted on an earlier visit don't carry over to the next one.
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    createClassProfileHero(game);
    engine->config->debug.NoActors.setValue(true);
    const MapId murmurwoods = pMapTable->GetMapInfo("out07.odm");
    const MapId temple = pMapTable->GetMapInfo("d22.blv");
    const QuestBit hostile = static_cast<QuestBit>(230);
    const QuestBit alarmed = static_cast<QuestBit>(203); // The temple's timer sets it along with the hostility.
    game.teleportTo(murmurwoods, Vec3f(-9754, -10226, 1890), 0); // Where the temple's exit puts the party.
    game.goToGame();
    travel(game, 501); // The temple's door.
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    game.tick(80); // The party spends four of the countdown's five minutes inside.
    travel(game, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, murmurwoods);
    ASSERT_FALSE(pParty->_questBits[hostile]);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(604))); // Declared Nightshade Brazier fixture.
    travel(game, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    auto hostility = tapes.questBit(hostile);
    auto alarm = tapes.questBit(alarmed);
    auto time = tapes.time();
    test.startTaping();
    for (int frame = 0; frame < 200 && !pParty->_questBits[hostile]; ++frame)
        game.tick(); // The temple looks for the brazier when its countdown runs out.
    test.stopTaping();
    EXPECT_EQ(hostility, tape(false, true));
    EXPECT_EQ(alarm, tape(false, true));
    EXPECT_GT(time.delta(), Duration::fromSeconds(270)); // The countdown runs from the entry, checked once per poll.
    EXPECT_LE(time.delta(), Duration::fromSeconds(340));
}

GAME_TEST(MM8MapTimers, RavenshoreTellsThePartyTheWolfHuntIsDoneOnItsTenMinuteCheck) {
    // Ravenshore checks on the wolf hunt every ten minutes. Once the den's wolves are dead and none is left in
    // Ravenshore, the first check after the party arrives finishes the hunt and shows its message on the status bar.
    const bool noActors = engine->config->debug.NoActors.value();
    auto &huntFix = engine->config->gameplay.FixMM8TwoMapHunts;
    const bool fixed = huntFix.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoActors.setValue(noActors);
        huntFix.setValue(fixed);
    });
    huntFix.setValue(false);
    createClassProfileHero(game);
    engine->config->debug.NoActors.setValue(true); // Ravenshore loads empty, so none of its wolves is alive.
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    constexpr int huntCheck = 132;
    const QuestBit huntDone = static_cast<QuestBit>(140);
    const QuestBit denCleared = static_cast<QuestBit>(141);
    pParty->_questBits.set(denCleared); // Progression fixture, the Dire Wolf Den's wolves were hunted down first.
    game.teleportTo(ravenshore, Vec3f(-20372, 16365, 2), 0); // Where the Dire Wolf Den's exit puts the party.
    game.goToGame();
    const auto &check = engine->_localEventMap.function(huntCheck);
    const auto text = std::ranges::find(check, EVENT_StatusText, &EvtInstruction::opcode);
    ASSERT_NE(text, check.end());
    const std::string message = engine->_levelStrings.at(text->data.text_id);

    auto statusTape = tapes.statusBar();
    auto doneTape = tapes.questBit(huntDone);
    auto clearedTape = tapes.questBit(denCleared);
    auto timeTape = tapes.time();
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 250 && !pParty->_questBits[huntDone]; ++frame)
        game.tick(); // Ravenshore checks on the hunt ten minutes after the party arrives.
    test.stopTaping();
    EXPECT_EQ(doneTape, tape(false, true));
    EXPECT_EQ(clearedTape, tape(true));
    EXPECT_EQ(std::ranges::count(statusTape, message), 1);
    EXPECT_EQ(statusTape.back(), message);
    EXPECT_GT(timeTape.delta(), Duration::fromSeconds(570)); // Counted from the arrival, checked once per poll.
    EXPECT_LE(timeTape.delta(), Duration::fromSeconds(640));
}
