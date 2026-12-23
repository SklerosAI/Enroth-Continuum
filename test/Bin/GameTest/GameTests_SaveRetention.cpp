#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "MM8ProfileTestHelpers.h"
#include "NativeSaveProfileForTest.h"

static std::set<std::string> saveNames(const NativeSaveProfileForTest &profile) {
    std::set<std::string> result;
    for (const auto &[name, bytes] : profile.saves())
        result.insert(name);
    return result;
}

static std::string mm7SaveTitle(const NativeSaveProfileForTest &profile, const std::string &name) {
    // Title stored in an MM7 save, empty when the file is missing or unreadable.
    try {
        SaveGameLite save;
        deserialize(Blob::fromString(profile.read("saves/" + name)), &save, tags::via<SaveGameLite_MM7>);
        return save.header.name;
    } catch (const std::exception &) {
        return {};
    }
}

static void saveIntoMM7Slot(EngineController &game, int row, bool typeName) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (typeName) {
        game.doubleClickGuiButton(fmt::format("SaveMenu_Slot{}", row)); // A double click starts the name input.
        game.tick(2);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    } else {
        game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row));
        game.tick(2);
    }
    game.pressGuiButton("SaveMenu_Save");
    game.tick(10); // The menu takes the thumbnail and writes the save.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM7SaveRetention, CrashSaveReplacesAnUnreadableCrashSave) {
    // An unreadable crashsave.mm7 refused every later crash save, so a crash in play saved nothing.
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    game.startNewGame();
    NativeSaveProfileForTest profile;
    std::filesystem::create_directory(profile.root() / "saves");
    profile.write("saves/crashsave.mm7", "crash save cut short");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto title = tapes.custom([&] { return mm7SaveTitle(profile, "crashsave.mm7"); });
    auto retained = tapes.custom([&] { return profile.retained(); });
    test.startTaping();
    game.tick(); // Record the slot before the crash.

    setCrashAutosaveEnabled(true);
    game.runGameRoutine([] {
        EXPECT_THROW(callWithCrashAutosave([] { throw Exception("Test crash"); }), Exception);
    });
    game.tick();

    EXPECT_EQ(names, tape(std::set<std::string>{"crashsave.mm7"}));
    EXPECT_EQ(title, tape(std::string(), std::string(crashAutosaveStoredTitle)));
    using Retained = std::map<std::string, std::pair<std::string, std::string>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"crashsave.mm7", {"mm7", "crash save cut short"}}}));
}

GAME_TEST(MM7SaveRetention, NewSaveSkipsANumberHeldByALoneBackup) {
    // A new save took the number of a slot that had only its backup left, and its next overwrite dropped that backup.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    saveIntoMM7Slot(game, 0, true);
    ASSERT_EQ(saveNames(profile), std::set<std::string>{"save000.mm7"});
    game.tick(100); // Five game minutes pass, so the next save differs.
    saveIntoMM7Slot(game, 1, false); // The new slot comes first, the save made above second.
    ASSERT_EQ(saveNames(profile), (std::set<std::string>{"save000.mm7", "save000.mm7.bak"}));
    std::filesystem::remove(profile.root() / "saves/save000.mm7");
    const std::string backup = profile.read("saves/save000.mm7.bak");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto kept = tapes.custom([&] { return profile.read("saves/save000.mm7.bak") == backup; });
    auto status = tapes.statusBar();
    test.startTaping();

    saveIntoMM7Slot(game, 0, true);

    EXPECT_EQ(names, tape(std::set<std::string>{"save000.mm7.bak"}, std::set<std::string>{"save000.mm7.bak", "save001.mm7"}));
    EXPECT_EQ(kept, tape(true));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
}

GAME_TEST(MM7SaveRetention, LoadMenuLoadsASlotLeftWithItsBackup) {
    // A slot that had only its valid backup left was missing from the Load menu.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    saveIntoMM7Slot(game, 0, true);
    game.tick(100); // Five game minutes pass, so the next save differs.
    saveIntoMM7Slot(game, 1, false); // The new slot comes first, the save made above second.
    std::filesystem::remove(profile.root() / "saves/save000.mm7");
    auto time = tapes.custom([] { return pParty->GetPlayingTime(); });
    auto names = tapes.custom([&] { return saveNames(profile); });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, "save000.mm7", &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.tick(2);
    game.skipLoadingScreen();
    game.tick(2);

    EXPECT_LT(time.back(), time.front()); // The backup is the save from five minutes earlier.
    EXPECT_EQ(names, tape(std::set<std::string>{"save000.mm7.bak"})); // Loading repairs nothing on disk.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm7");
}

GAME_TEST(MM8SaveRetention, QuickSaveReplacesAnUnreadableQuickSave) {
    // An unreadable quicksave refused every later quick save into its slot.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // The next quick save goes into quicksave0.mm8.
    std::filesystem::create_directory(profile.root() / "saves");
    profile.write("saves/quicksave0.mm8", "quick save cut short");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto retained = tapes.custom([&] { return profile.retained(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the slot before the save.

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(3);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3); // The menu dispatches clicks after presenting the current frame.

    EXPECT_EQ(names, tape(std::set<std::string>{"quicksave0.mm8"}));
    using Retained = std::map<std::string, std::pair<std::string, std::string>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"quicksave0.mm8", {"mm8", "quick save cut short"}}}));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(loadMenuRefusal("quicksave0.mm8"), std::string());
}

GAME_TEST(MM8SaveRetention, SlotTheLoadMenuRetainedCanBeSavedAgain) {
    // After the Load menu moved a slot's malformed save aside, the slot kept only its backup and refused every save.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    saveClassProfile(game, true);
    game.tick(100); // Five game minutes pass, so the next save differs.
    saveClassProfile(game, false);
    const std::string backup = profile.read("saves/save000.mm8.bak");
    profile.write("saves/save000.mm8", "save cut short");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto kept = tapes.custom([&] { return profile.read("saves/save000.mm8.bak") == backup; });
    auto retained = tapes.custom([&] { return profile.retained(); });
    test.startTaping();
    game.tick(); // Record the slot before the Load menu opens.

    loadClassProfile(game, "save000.mm8");
    saveClassProfile(game, false);

    using Names = std::set<std::string>;
    EXPECT_EQ(names, tape(Names{"save000.mm8", "save000.mm8.bak"}, Names{"save000.mm8.bak"}, Names{"save000.mm8", "save000.mm8.bak"}));
    EXPECT_EQ(kept, tape(true));
    using Retained = std::map<std::string, std::pair<std::string, std::string>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"save000.mm8", {"mm8", "save cut short"}}}));
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), std::string());
}
