#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SessionRng.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Json/Json.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8DragoonTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "NativeSaveProfileForTest.h"

static std::set<std::string> saveNames(const NativeSaveProfileForTest &profile) {
    std::set<std::string> result;
    if (std::filesystem::exists(profile.root() / "saves"))
        for (const auto &entry : std::filesystem::directory_iterator(profile.root() / "saves"))
            result.insert(entry.path().filename().string());
    return result;
}

static constexpr std::uintmax_t oversizedSaveBytes = 64 * 1024 * 1024 + 1; // One byte over the size limit of every title.

static std::map<std::string, std::pair<std::string, std::uintmax_t>> retainedSizes(const NativeSaveProfileForTest &profile) {
    // Original file name mapped to the notice's game ID and the size of the retained file.
    std::map<std::string, std::pair<std::string, std::uintmax_t>> result;
    if (!std::filesystem::exists(profile.root() / "quarantined-saves"))
        return result;
    for (const auto &transaction : std::filesystem::directory_iterator(profile.root() / "quarantined-saves")) {
        const Json notice = Json::parse(profile.read(fmt::format("quarantined-saves/{}/notice.json", transaction.path().filename().string())));
        const std::string file = notice.at("file").get<std::string>();
        result.emplace(file, std::pair(notice.at("game").get<std::string>(), std::filesystem::file_size(transaction.path() / file)));
    }
    return result;
}

static bool fitsSizeLimit(const NativeSaveProfileForTest &profile, const std::string &name) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(profile.root() / "saves" / name, error);
    return !error && size < oversizedSaveBytes;
}

static void quickLoadBackupOnlyQuickSave(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool fromMainMenu) {
    // Quick saves, leaves only the backup of the quick save and presses F9 five game minutes later.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // The quick save goes into quicksave0.mm7.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    std::filesystem::rename(profile.root() / "saves/quicksave0.mm7", profile.root() / "saves/quicksave0.mm7.bak");
    game.tick(100);
    auto time = tapes.custom([] { return pParty->GetPlayingTime(); });
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto loaded = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto screen = tapes.screen();
    test.startTaping();
    game.tick();

    if (fromMainMenu)
        game.goToMainMenu();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick(2);

    EXPECT_LT(time.back(), time.front());
    EXPECT_EQ(names, tape(std::set<std::string>{"quicksave0.mm7.bak"}));
    EXPECT_EQ(loaded.back(), "quicksave0.mm7");
    EXPECT_EQ(screen.back(), SCREEN_GAME);
}

static std::vector<bool> weekdayStates(const TestMultiTape<std::string> &text) {
    // Whether each frame drew a weekday name, with repeats folded.
    std::vector<bool> result;
    for (const auto &frame : text) {
        const bool drawn = std::ranges::any_of(frame, [](const std::string &line) {
            for (unsigned day = 0; day < 7; day++)
                if (line.contains(localization->dayName(day)))
                    return true;
            return false;
        });
        if (result.empty() || result.back() != drawn)
            result.push_back(drawn);
    }
    return result;
}

static int loadMenuRow(std::string_view fileName) {
    // Row of a slot in the open Load menu, -1 when the menu doesn't list it.
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, fileName, &SavegameSlot::fileName);
    return found == slots.end() ? -1 : static_cast<int>(found - slots.begin());
}

static void rewriteMM8Save(const NativeSaveProfileForTest &profile, const std::string &name, bool unterminatedTitle,
                           std::optional<int64_t> playingTicks, bool newerRng) {
    // Rewrites the header and the gameplay RNG leaf of an MM8 save in place.
    MM8SaveEnvelope envelope;
    deserialize(Blob::fromString(profile.read("saves/" + name)), &envelope);
    MM8SessionHeader header;
    deserialize(envelope.read("header.bin"), &header);
    if (playingTicks)
        header.setPlayingTimeTicks(*playingTicks);
    Blob headerBytes;
    serialize(header, &headerBytes);
    std::string headerText(headerBytes.str());
    if (unterminatedTitle)
        std::fill_n(headerText.begin(), 20, 'X'); // The title field is 20 bytes.
    envelope.upsert("header.bin", Blob::fromString(std::move(headerText)));
    if (newerRng) {
        std::string rng(envelope.read(MM8_SESSION_RNG_ENTRY).str());
        rng[4] = static_cast<char>(rng[4] + 1); // The leaf's version word.
        envelope.upsert(MM8_SESSION_RNG_ENTRY, Blob::fromString(std::move(rng)));
    }
    Blob bytes;
    serialize(envelope, &bytes);
    profile.write("saves/" + name, std::string(bytes.str()));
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

static std::optional<Time> mm7SaveTime(const NativeSaveProfileForTest &profile, const std::string &name) {
    // Game time stored in an MM7 save, nothing when the file is missing or unreadable.
    try {
        SaveGameLite save;
        deserialize(Blob::fromString(profile.read("saves/" + name)), &save, tags::via<SaveGameLite_MM7>);
        return save.header.playingTime;
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

static void saveIntoMM7Slot(EngineController &game, int row, bool typeName) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (typeName) {
        game.doubleClickGuiButton(fmt::format("SaveMenu_Slot{}", row));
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
    // An unreadable crash autosave prevented the game from saving on its next crash.
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    game.startNewGame();
    NativeSaveProfileForTest profile;
    std::filesystem::create_directory(profile.root() / "saves");
    profile.write("saves/crashsave.mm7", "crash save cut short");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto title = tapes.custom([&] { return mm7SaveTitle(profile, "crashsave.mm7"); });
    auto retained = tapes.custom([&] { return profile.retained(); });
    test.startTaping();
    game.tick();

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
    // Creating a save reused the slot number of a backup-only save.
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

    EXPECT_LT(time.back(), time.front());
    EXPECT_EQ(names, tape(std::set<std::string>{"save000.mm7.bak"}));
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm7");
}

GAME_TEST(MM7SaveRetention, LoadMenuShowsTheBackupItLoads) {
    // The Load menu showed the date of a save that doesn't load, while Load loaded its backup.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    saveIntoMM7Slot(game, 0, true);
    game.tick(100); // Five game minutes pass, so the next save differs.
    saveIntoMM7Slot(game, 1, false); // The new slot comes first, the save made above second.
    SaveGame_MM7 broken;
    deserialize(Blob::fromString(profile.read("saves/save000.mm7")), &broken);
    broken.mapDeltas.clear(); // The header still reads, but the save has no state for the map the party is on.
    Blob brokenBytes;
    serialize(broken, &brokenBytes);
    profile.write("saves/save000.mm7", std::string(static_cast<const char *>(brokenBytes.data()), brokenBytes.size()));
    auto shown = tapes.custom([&]() -> std::string {
        // Which of the slot's two files the Load menu shows the date of.
        const auto *menu = dynamic_cast<GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get()); // The Load menu draws frames while it builds.
        if (current_screen_type != SCREEN_LOADGAME || !menu)
            return {};
        const auto &slots = menu->slots();
        const auto found = std::ranges::find(slots, "save000.mm7", &SavegameSlot::fileName);
        if (found == slots.end())
            return "missing";
        if (found->header.playingTime == mm7SaveTime(profile, "save000.mm7.bak"))
            return "backup";
        return found->header.playingTime == mm7SaveTime(profile, "save000.mm7") ? "primary" : "neither";
    });
    auto time = tapes.custom([] { return pParty->GetPlayingTime(); });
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

    EXPECT_EQ(shown, tape(std::string(), std::string("backup"), std::string()));
    EXPECT_LT(time.back(), time.front());
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM7SaveRetention, LoadMenuLeavesOutADateBeforeTheCalendar) {
    // Selecting a save whose header held a negative game time read a weekday name out of bounds in the Load menu.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    saveIntoMM7Slot(game, 0, true);
    saveIntoMM7Slot(game, 0, true);
    ASSERT_EQ(saveNames(profile), (std::set<std::string>{"save000.mm7", "save001.mm7"}));
    SaveGame_MM7 damaged;
    deserialize(Blob::fromString(profile.read("saves/save000.mm7")), &damaged);
    damaged.header.playingTime = -Time::fromDays(1).ticks();
    Blob damagedBytes;
    serialize(damaged, &damagedBytes);
    profile.write("saves/save000.mm7", std::string(damagedBytes.str()));
    auto text = tapes.allGUIWindowsText();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    for (const char *name : {"save000.mm7", "save001.mm7"}) {
        const int row = loadMenuRow(name);
        ASSERT_NE(row, -1);
        game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row));
        game.tick(2);
    }

    EXPECT_EQ(weekdayStates(text), std::vector<bool>({false, true}));
}

GAME_TEST(MM7SaveRetention, QuickLoadInGameLoadsAQuickSaveLeftWithItsBackup) {
    // F9 in the game refused a quick save slot that had only its valid backup left.
    quickLoadBackupOnlyQuickSave(game, test, tapes, false);
}

GAME_TEST(MM7SaveRetention, QuickLoadInMainMenuLoadsAQuickSaveLeftWithItsBackup) {
    // F9 in the main menu refused a quick save slot that had only its valid backup left.
    quickLoadBackupOnlyQuickSave(game, test, tapes, true);
}

GAME_TEST(MM7SaveRetention, QuickSaveReplacesAnOversizedQuickSave) {
    // A quick save file over the size limit refused every later quick save into its slot.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // Quick saves go into quicksave0.mm7.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    ASSERT_EQ(saveNames(profile), std::set<std::string>{"quicksave0.mm7"});
    std::filesystem::resize_file(profile.root() / "saves/quicksave0.mm7", oversizedSaveBytes);
    engine->config->gameplay.QuickSavesCount.setValue(4);
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto fits = tapes.custom([&] { return fitsSizeLimit(profile, "quicksave0.mm7"); });
    auto retained = tapes.custom([&] { return retainedSizes(profile); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();

    EXPECT_EQ(names, tape(std::set<std::string>{"quicksave0.mm7"}));
    EXPECT_EQ(fits, tape(false, true));
    using Retained = std::map<std::string, std::pair<std::string, std::uintmax_t>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"quicksave0.mm7", {"mm7", oversizedSaveBytes}}}));
    EXPECT_MISSES(status, localization->str(LSTR_ERROR));
}

GAME_TEST(MM8SaveRetention, QuickSaveReplacesAnOversizedQuickSave) {
    // A quick save file over the size limit refused every later quick save into its slot.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // Quick saves go into quicksave0.mm8.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    ASSERT_EQ(saveNames(profile), std::set<std::string>{"quicksave0.mm8"});
    std::filesystem::resize_file(profile.root() / "saves/quicksave0.mm8", oversizedSaveBytes);
    engine->config->gameplay.QuickSavesCount.setValue(4);
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto fits = tapes.custom([&] { return fitsSizeLimit(profile, "quicksave0.mm8"); });
    auto retained = tapes.custom([&] { return retainedSizes(profile); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();

    EXPECT_EQ(names, tape(std::set<std::string>{"quicksave0.mm8"}));
    EXPECT_EQ(fits, tape(false, true));
    using Retained = std::map<std::string, std::pair<std::string, std::uintmax_t>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"quicksave0.mm8", {"mm8", oversizedSaveBytes}}}));
    EXPECT_MISSES(status, std::string("MM8 save could not be confirmed."));
}

GAME_TEST(MM8SaveRetention, LoadMenuLeavesOutADateBeforeTheCalendar) {
    // Selecting a save from a newer game whose header held a negative game time read a weekday name out of bounds.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // The quick save goes into quicksave0.mm8.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    saveClassProfile(game, true);
    rewriteMM8Save(profile, "save000.mm8", false, -Time::fromDays(1).ticks(), true);
    auto text = tapes.allGUIWindowsText();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3); // The menu dispatches clicks after presenting the current frame.
    ASSERT_EQ(loadMenuRefusal("save000.mm8"), std::string("MM8 save needs a newer gameplay RNG reader"));
    for (const char *name : {"save000.mm8", "quicksave0.mm8"}) {
        const int row = loadMenuRow(name);
        ASSERT_NE(row, -1);
        game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row));
        game.tick(2);
    }

    EXPECT_EQ(weekdayStates(text), std::vector<bool>({false, true}));
}

GAME_TEST(MM8SaveRetention, LoadMenuListsASaveFromANewerGameWithAnUnterminatedTitle) {
    // Opening the Load menu threw out of the menu when a save from a newer game had an unterminated title.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    saveClassProfile(game, true);
    rewriteMM8Save(profile, "save000.mm8", true, std::nullopt, true);
    auto screen = tapes.screen();
    auto names = tapes.custom([&] { return saveNames(profile); });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);

    ASSERT_EQ(screen.back(), SCREEN_LOADGAME);
    EXPECT_EQ(names, tape(std::set<std::string>{"save000.mm8"}));
    const int row = loadMenuRow("save000.mm8");
    ASSERT_NE(row, -1);
    EXPECT_EQ(saveLoadMenu()->slots()[row].refusal, "MM8 save needs a newer gameplay RNG reader");
    EXPECT_EQ(saveLoadMenu()->slots()[row].header.name, "save000"); // The file name stands in for the title.
}

GAME_TEST(MM8SaveRetention, LoadMenuRetainsASaveWithAnUnterminatedTitle) {
    // A save with an unterminated title was left out of the Load menu without being moved aside.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    saveClassProfile(game, true);
    rewriteMM8Save(profile, "save000.mm8", true, std::nullopt, false);
    const std::string damaged = profile.read("saves/save000.mm8");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto retained = tapes.custom([&] {
        std::map<std::string, std::pair<std::string, bool>> result; // Original name to the notice's game and whether the bytes are intact.
        for (const auto &[name, kept] : profile.retained())
            result.emplace(name, std::pair(kept.first, kept.second == damaged));
        return result;
    });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);

    EXPECT_EQ(names, tape(std::set<std::string>{"save000.mm8"}, std::set<std::string>{}));
    using Retained = std::map<std::string, std::pair<std::string, bool>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"save000.mm8", {"mm8", true}}}));
    EXPECT_EQ(loadMenuRow("save000.mm8"), -1);
}

GAME_TEST(MM8SaveRetention, QuickSaveKeepsAQuickSaveThatLoadsWithTheDragoonClass) {
    // With the Dragoon option off, a quick save over a Dragoon quick save moved that loadable save aside.
    auto live = std::exchange(engine->_mm8SessionResources, engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_INCLUDED));
    auto standby = std::move(engine->_mm8StandbySessionResources);
    mm8::mods::setDragoonClassAdopted(true); // The game runs with the Dragoon option on.
    const auto restore = [&] {
        if (live)
            engine->_mm8SessionResources = std::move(live);
        engine->_mm8StandbySessionResources = std::move(standby);
        mm8::mods::setDragoonClassAdopted(false);
    };
    MM_AT_SCOPE_EXIT(restore());
    NativeSaveProfileForTest profile;
    dragoon_test::begin(game);
    dragoon_test::finish(game);
    engine->config->gameplay.QuickSavesCount.setValue(4); // Quick saves go into quicksave0.mm8.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    ASSERT_TRUE(std::filesystem::exists(profile.root() / "saves/quicksave0.mm8"));
    const std::string dragoonSave = profile.read("saves/quicksave0.mm8");
    restore(); // The game starts again with the option off.
    game.goToMainMenu();
    createClassProfileHero(game);
    engine->config->gameplay.QuickSavesCount.setValue(4);
    auto quickSaves = tapes.custom([&] {
        std::set<std::string> result;
        for (const std::string &name : saveNames(profile))
            if (name.starts_with("quicksave"))
                result.insert(name);
        return result;
    });
    auto kept = tapes.custom([&] { return profile.read("saves/quicksave0.mm8.bak") == dragoonSave; });
    auto retained = tapes.custom([&] { return profile.retained().size(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();

    using Names = std::set<std::string>;
    EXPECT_EQ(quickSaves, tape(Names{"quicksave0.mm8"}, Names{"quicksave0.mm8", "quicksave0.mm8.bak"}));
    EXPECT_EQ(kept, tape(false, true));
    EXPECT_EQ(retained, tape(static_cast<size_t>(0)));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
}

GAME_TEST(MM8SaveRetention, RecruitCheckpointKeepsASaveThatLoadsWithTheDragoonClass) {
    // With the Dragoon option off, adding recruits refused to save over a numbered save that loads with the Dragoon class.
    auto live = std::exchange(engine->_mm8SessionResources, engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_INCLUDED));
    auto standby = std::move(engine->_mm8StandbySessionResources);
    mm8::mods::setDragoonClassAdopted(true); // The game runs with the Dragoon option on.
    const auto restore = [&] {
        if (live)
            engine->_mm8SessionResources = std::move(live);
        engine->_mm8StandbySessionResources = std::move(standby);
        mm8::mods::setDragoonClassAdopted(false);
    };
    MM_AT_SCOPE_EXIT(restore());
    NativeSaveProfileForTest profile;
    dragoon_test::begin(game);
    dragoon_test::finish(game);
    saveClassProfile(game, true);
    const std::string dragoonSave = profile.read("saves/save000.mm8");
    restore(); // The game starts again with the option off.
    game.goToMainMenu();
    createClassProfileHero(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(saveLoadMenu()->slots()[0].fileName, ""); // The New Save row.
    game.pressGuiButton("SaveMenu_Slot0");
    game.tick(2);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(8);
    ASSERT_EQ(engine->_lastLoadedSaveFileName, "save001.mm8");

    // The player adds a recruit to recruits.json and starts the game again.
    const auto &portraits = engine->_mm8SessionResources->view().portraits.nativeClasses;
    const auto knightFace = std::ranges::find_if(portraits, [](int native) { return native / 2 == 2; });
    ASSERT_NE(knightFace, portraits.end());
    const int face = static_cast<int>(knightFace - portraits.begin());
    std::filesystem::create_directories(profile.root() / "mods/mm8");
    profile.write(std::string(mm8::customRecruitManifestPath), fmt::format(R"({{"version":1,"game":"mm8","definitions":[
        {{"id":"test.checkpoint:knight","version":1,"name":"Checkpoint Knight","nativeClass":4,"portrait":{},"voice":{},
          "equipment":"none","level":3}}],
        "instances":[{{"id":"test.checkpoint:recruit","definition":"test.checkpoint:knight","version":1}}]}})", face, face));
    game.goToMainMenu();
    auto previous = std::exchange(engine->_mm8SessionResources, engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_FROM_OPTION));
    MM_AT_SCOPE_EXIT({
        game.goToMainMenu();
        engine->_mm8SessionResources = std::move(previous);
    });
    loadClassProfile(game, "save001.mm8");
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_ConfiguredOffer") && button->label.contains("test.checkpoint:recruit");
    });
    ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
    game.pressGuiButton((*offer)->id);
    game.tick();
    game.pressGuiButton("MM8Inn_AddToCampaign");
    game.tick(3); // The Inn queues the Save menu, retires itself and the menu opens.
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    const int row = loadMenuRow("save000.mm8");
    ASSERT_NE(row, -1);
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    auto primaryIsDragoon = tapes.custom([&] { return profile.read("saves/save000.mm8") == dragoonSave; });
    auto backupIsDragoon = tapes.custom([&] { return profile.read("saves/save000.mm8.bak") == dragoonSave; });
    auto recruited = tapes.custom([] { return pParty->pCharacters.mm8RosterForInstance("test.checkpoint:recruit").has_value(); });
    auto retained = tapes.custom([&] { return profile.retained().size(); });
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);

    EXPECT_EQ(primaryIsDragoon, tape(true, false));
    EXPECT_EQ(backupIsDragoon, tape(false, true));
    EXPECT_EQ(recruited, tape(false, true));
    EXPECT_EQ(retained, tape(static_cast<size_t>(0)));
    EXPECT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_MISSES(status, std::string("Recruits were not added; the checkpoint could not be saved."));
}

GAME_TEST(MM8SaveRetention, QuickSaveReplacesAnUnreadableQuickSave) {
    // An unreadable quick save blocked later writes to its slot.
    createClassProfileHero(game);
    NativeSaveProfileForTest profile;
    engine->config->gameplay.QuickSavesCount.setValue(4); // The next quick save goes into quicksave0.mm8.
    std::filesystem::create_directory(profile.root() / "saves");
    profile.write("saves/quicksave0.mm8", "quick save cut short");
    auto names = tapes.custom([&] { return saveNames(profile); });
    auto retained = tapes.custom([&] { return profile.retained(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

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
    // A slot with only its backup refused saves after the Load menu retained its malformed primary.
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
    game.tick();

    loadClassProfile(game, "save000.mm8");
    saveClassProfile(game, false);

    using Names = std::set<std::string>;
    EXPECT_EQ(names, tape(Names{"save000.mm8", "save000.mm8.bak"}, Names{"save000.mm8.bak"}, Names{"save000.mm8", "save000.mm8.bak"}));
    EXPECT_EQ(kept, tape(true));
    using Retained = std::map<std::string, std::pair<std::string, std::string>>;
    EXPECT_EQ(retained, tape(Retained(), Retained{{"save000.mm8", {"mm8", "save cut short"}}}));
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), std::string());
}
