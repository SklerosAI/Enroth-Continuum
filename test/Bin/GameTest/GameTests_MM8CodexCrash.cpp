#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <string>

#include "Testing/Game/GameTest.h"

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "GUI/UI/UISaveLoad.h"

#include "Library/StackTrace/BoundedCrashAction.h"

namespace {
void beginCrashProfile(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    setCrashAutosaveEnabled(true);
}
} // namespace

GAME_TEST(MM8FatalCrashProfile, DISABLED_Prepare) {
    // A fatal-exit test starts from a real ordinary save, never from fabricated crash-save bytes.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto files = tapes.custom([] { return profileSaveFiles(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    EXPECT_TRUE(files.back().contains("save000.mm8"));
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_Abort) {
    // abort previously wrote no crash autosave. The isolated profile runner expects SIGABRT, then loads the new file.
    ASSERT_NO_FATAL_FAILURE(beginCrashProfile(game));
    auto watchdog = makeFatalCrashAutosave();
    ASSERT_NE(watchdog, nullptr);
    game.runGameRoutine([] { std::abort(); });
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_Terminate) {
    // std::terminate previously bypassed the crash-save path.
    ASSERT_NO_FATAL_FAILURE(beginCrashProfile(game));
    auto watchdog = makeFatalCrashAutosave();
    ASSERT_NE(watchdog, nullptr);
    game.runGameRoutine([] { std::terminate(); });
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_FatalSignal) {
    // A native fatal signal must reach the same dedicated-slot attempt.
    ASSERT_NO_FATAL_FAILURE(beginCrashProfile(game));
    auto watchdog = makeFatalCrashAutosave();
    ASSERT_NE(watchdog, nullptr);
    game.runGameRoutine([] { std::raise(SIGSEGV); });
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_AbortWithoutCrashFix) {
    // The explicit off switch retains the old fatal-exit behavior without publishing a crash slot.
    ASSERT_NO_FATAL_FAILURE(beginCrashProfile(game));
    engine->config->gameplay.FixCrashAutosaveOnAbort.setValue(false);
    auto watchdog = makeFatalCrashAutosave();
    ASSERT_EQ(watchdog, nullptr);
    game.runGameRoutine([] { std::abort(); });
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_Verify) {
    // Successful file creation alone did not prove that a crash save could be loaded in another process.
    auto selected = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "crashsave.mm8"));
    EXPECT_CONTAINS(selected, "crashsave.mm8");
    EXPECT_GT(health.back(), 0);
}

GAME_TEST(MM8FatalCrashProfile, DISABLED_Capture) {
    // The crash slot must be visible with its localized warning title in the actual Load menu.
    const char *path = std::getenv("MM8_CRASH_SAVE_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, "crashsave.mm8", &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick();
    EXPECT_EQ(saveLoadMenu()->selectedSlot().header.name, crashAutosaveTitle());
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
