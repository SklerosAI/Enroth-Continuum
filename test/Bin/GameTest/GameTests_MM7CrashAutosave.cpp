#include <map>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"

#include "GUI/GUIWindow.h"

#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static void crashGame(EngineController &game) {
    // An exception leaves the code that runs the game, the way one leaves the game loop when the game crashes.
    game.runGameRoutine([] {
        EXPECT_THROW(callWithCrashAutosave([] { throw Exception("Test crash"); }), Exception);
    });
}

static SaveGameHeader crashAutosaveHeader() {
    // Header of the crash autosave, empty while there is none.
    SaveGameLite save;
    if (ufs->exists("saves/crashsave.mm7"))
        deserialize(ufs->read("saves/crashsave.mm7"), &save, tags::via<SaveGameLite_MM7>);
    return save.header;
}

static std::map<std::string, std::string> otherSaves() {
    // Every file in the saves folder but the crash autosave and its backup, with its bytes.
    std::map<std::string, std::string> result;
    for (const DirectoryEntry &entry : ufs->ls("saves"))
        if (!entry.name.starts_with("crashsave."))
            result.emplace(entry.name, std::string(ufs->read("saves/" + entry.name).str()));
    return result;
}

GAME_TEST(MM7CrashAutosave, WritesOnlyItsOwnSlot) {
    // A crash in play saves into the crash autosave, which the Load menu shows. A crash off the game screen, or while
    // the crash autosave is off as it is for tests and traces, saves nothing. No other save changes.
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    game.startNewGame();
    auto screen = tapes.screen();
    auto crashTitle = tapes.custom([] { return crashAutosaveHeader().name; });
    auto crashTime = tapes.custom([] { return crashAutosaveHeader().playingTime; });
    auto others = tapes.custom([] { return otherSaves(); });
    auto texts = tapes.drawnTexts();
    test.startTaping();

    crashGame(game);
    game.tick(100); // Five game minutes pass.
    setCrashAutosaveEnabled(true);
    crashGame(game);
    game.tick(100);
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(100); // The character screen closes and five more game minutes pass.
    crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);

    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_MENU, SCREEN_LOADGAME));
    EXPECT_EQ(crashTitle, tape(std::string(), std::string(crashAutosaveStoredTitle)));
    ASSERT_EQ(crashTime.size(), 3); // None, then the first crash on, then the last one replaced it.
    EXPECT_LT(crashTime[1], crashTime[2]);
    EXPECT_EQ(others.size(), 1);
    EXPECT_EQ(others.front().size(), 1);
    EXPECT_TRUE(others.front().contains("autosave.mm7")); // The new game's autosave.
    EXPECT_CONTAINS(texts.flatten(), [](const DrawnText &text) { return text.text == crashAutosaveTitle(); });
}

GAME_TEST(MM7CrashAutosave, LoadMenuUsesTheCurrentLanguageForItsCrashSlot) {
    // A crash save made in another language kept its old English title in the Load menu.
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] { localization->initialize(); }));
    game.startNewGame();
    setCrashAutosaveEnabled(true);
    crashGame(game);
    game.runGameRoutine([] {
        auto *resources = engine->resources();
        const std::string global = std::string(resources->eventsData("global.txt").str()) +
            "\r\n16\t\"Translated autosave fixture\"\r\n";
        localization->initialize(GameTitle::MM7, global, resources->eventsData("class.txt").str(),
            resources->eventsData("skilldes.txt").str(), resources->eventsData("stats.txt").str());
    });
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    EXPECT_CONTAINS(texts.flatten(), [](const DrawnText &text) { return text.text == "(!) Translated autosave fixture"; });
}
