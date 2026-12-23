#include <functional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM6SideQuests.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"

struct ClockTapes {
    TestTape<Time> time;
    TestMultiTape<std::string> texts;
    TestTape<std::string> status;
    TestTape<ScreenType> screen;
};

static ClockTapes clockTapes(CommonTapeRecorder &tapes) {
    return {tapes.time(), tapes.allGUIWindowsText(), tapes.statusBar(), tapes.screen()};
}

static void waitUntilMidnight(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 24 && pParty->GetPlayingTime().toCivilTime().hour != 0; hour++) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime > 0_ticks; frame++)
            game.tick();
    }
    game.tick(); // The rest screen draws the finished wait's time on the next frame.
}

static void checkMidnightClocks(EngineController &game, const ClockTapes &tapes, const std::function<void()> &hoverClock,
                                bool hasCalendar) {
    const std::string &am = localization->amPm(false);
    const std::string &pm = localization->amPm(true);
    ASSERT_NO_FATAL_FAILURE(waitUntilMidnight(game));
    const CivilTime rest = tapes.time.back().toCivilTime();
    ASSERT_EQ(rest.hour, 0);
    EXPECT_CONTAINS(tapes.texts.back(), fmt::format("12:{:02} {}", rest.minute, am));
    EXPECT_CONTAINS(tapes.texts.flatten(), fmt::format("11:{:02} {}", rest.minute, pm));
    EXPECT_CONTAINS(tapes.texts.flatten(), fmt::format("12:{:02} {}", rest.minute, pm));

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    hoverClock();
    game.tick();
    const CivilTime hint = tapes.time.back().toCivilTime();
    ASSERT_EQ(hint.hour, 0);
    EXPECT_EQ(tapes.status.back(), fmt::format("12:{:02}{} {} {} {} {}", hint.minute, am, localization->dayName(hint.dayOfWeek - 1),
                                               hint.day, localization->monthName(hint.month - 1), hint.year));

    if (hasCalendar) {
        game.pressAndReleaseKey(PlatformKey::KEY_T);
        game.tick();
        const CivilTime calendar = tapes.time.back().toCivilTime();
        ASSERT_EQ(calendar.hour, 0);
        EXPECT_CONTAINS(tapes.texts.back(), fmt::format("{}\t100:\t11012:{:02} {} - {}", localization->str(LSTR_TIME), calendar.minute,
                                                        am, localization->str(LSTR_NIGHT)));
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    EXPECT_EQ(tapes.screen.back(), SCREEN_GAME);
}

GAME_TEST(MM6Clocks, MidnightReadsAsTwelveAm) {
    // The rest screen, the clock hint and the calendar showed the midnight hour as 0 instead of 12.
    engine->config->debug.NoActors.setValue(true);
    startMM6SideQuestGame(game);
    const ClockTapes clocks = clockTapes(tapes);
    test.startTaping();
    checkMidnightClocks(game, clocks, [&] { game.moveMouse(517, 12); }, true);
}

GAME_TEST(MM7Clocks, MidnightReadsAsTwelveAm) {
    // The rest screen, the clock hint, the calendar and the save slot showed the midnight hour as 0 instead of 12.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    ufs->remove("saves/autosave.mm7");
    const ClockTapes clocks = clockTapes(tapes);
    test.startTaping();
    checkMidnightClocks(game, clocks, [&] { game.moveMouse(550, 60); }, true);

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // Double click starts the name input.
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_0);
    game.tick(2);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(10);
    ASSERT_TRUE(ufs->exists("saves/save000.mm7"));
    const CivilTime saved = clocks.time.back().toCivilTime();
    ASSERT_EQ(saved.hour, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm7");
    EXPECT_CONTAINS(clocks.texts.back(), fmt::format("{} 12:{:02} {}\n{} {} {}", localization->dayName(saved.dayOfWeek - 1),
                                                     saved.minute, localization->amPm(false), saved.day,
                                                     localization->monthName(saved.month - 1), saved.year));
}

GAME_TEST(MM8Clocks, MidnightReadsAsTwelveAm) {
    // The rest screen and the clock hint showed the midnight hour as 0 instead of 12.
    engine->config->debug.NoActors.setValue(true);
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const ClockTapes clocks = clockTapes(tapes);
    test.startTaping();
    checkMidnightClocks(game, clocks, [&] { game.hoverGuiButton("Game_Minimap"); }, false); // MM8 has no calendar to open.
}
