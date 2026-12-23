#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UISaveLoad.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

#include "MM8ProfileTestHelpers.h"

struct OriginalSaveState {
    std::string map;
    std::vector<std::string> names;
    std::vector<int> levels;
    int64_t gold = 0;
    int64_t food = 0;

    bool operator==(const OriginalSaveState &) const = default;
};

static OriginalSaveState readOriginalSave(const Blob &bytes, GameTitle title) {
    OriginalSaveState result;
    if (title == GameTitle::MM8) {
        MM8SaveEnvelope envelope;
        deserialize(bytes, &envelope);
        MM8SessionHeader header;
        deserialize(envelope.read("header.bin"), &header);
        const MM8PartyRecord party(envelope.read("party.bin"));
        const auto globals = readMM8PartyGlobals(party);
        result.map = ascii::toLower(header.mapName());
        result.gold = globals.gold;
        result.food = globals.food;
        for (int index : party.activeRosterIndexes()) {
            const MM8CharacterRecord character = party.character(index);
            result.names.emplace_back(character.name());
            result.levels.push_back(character.baseLevel());
        }
    } else {
        const LodReader reader(Blob::share(bytes), LOD_ALLOW_DUPLICATES);
        SaveGameHeader_MM7 wireHeader;
        deserialize(reader.read("header.bin"), &wireHeader);
        SaveGameHeader header;
        reconstruct(wireHeader, &header);
        auto party = std::make_unique<Party_MM7>();
        deserialize(reader.read("party.bin"), party.get());
        result.map = ascii::toLower(header.locationName);
        result.gold = party->numGold;
        result.food = party->numFoodRations;
        for (const auto &character : party->characters) {
            const auto end = std::ranges::find(character.name, '\0');
            result.names.emplace_back(character.name.begin(), end);
            result.levels.push_back(character.level);
        }
    }
    return result;
}

static OriginalSaveState liveOriginalSave() {
    OriginalSaveState state;
    if (engine->_currentLoadedMapId != MAP_INVALID)
        state.map = ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    state.gold = pParty->GetGold();
    state.food = pParty->GetFood();
    for (const Character &character : pParty->pCharacters) {
        state.names.push_back(character.name);
        state.levels.push_back(character.uLevel);
    }
    return state;
}

static void expectOriginalSave(const OriginalSaveState &actual, const OriginalSaveState &expected) {
    EXPECT_TRUE(actual.map == expected.map) << "Loaded map differs from the original header";
    ASSERT_EQ(actual.names.size(), expected.names.size());
    EXPECT_TRUE(actual.names == expected.names) << "Loaded party names or order differ from the original party record";
    EXPECT_TRUE(actual.levels == expected.levels) << "Loaded base levels differ from the original party record";
    EXPECT_TRUE(actual.gold == expected.gold) << "Loaded gold differs from the original party record";
    EXPECT_TRUE(actual.food == expected.food) << "Loaded food differs from the original party record";
}

static void loadOriginalSaveThroughMenu(EngineController &game, std::string_view name, GameTitle title) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto slot = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(slot, slots.end()) << "Original-save slot is missing from the Load menu";
    ASSERT_LT(slot - slots.begin(), title == GameTitle::MM8 ? 10 : 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot - slots.begin()));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, name);
    ASSERT_TRUE(saveLoadMenu()->hasLoadableSelectedSlot()) << "Load menu refused the slot";
    game.pressGuiButton("LoadMenu_Load");
    if (title == GameTitle::MM8) {
        ASSERT_NO_FATAL_FAILURE(finishClassProfileLoad(game));
    } else {
        game.skipLoadingScreen();
        game.tick();
    }
}

static void saveOriginalCampaignAsNewSlot(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Slot0");
    game.tick(2);
    ASSERT_TRUE(saveLoadMenu()->selectedSlot().fileName.empty());
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    for (int frame = 0; frame < 3 && current_screen_type == SCREEN_SAVEGAME; ++frame)
        game.tick();
}

static void exerciseOriginalSave(EngineController &game, TestController &test, CommonTapeRecorder &tapes, GameTitle title, std::string_view name) {
    const char *setting = title == GameTitle::MM8 ? "ENROTH_MM8_NATIVE_SAVE_DIR" : "ENROTH_MM7_NATIVE_SAVE_DIR";
    const char *directory = std::getenv(setting);
    if (!directory || !*directory)
        GTEST_SKIP() << "Set " << setting << " to the private directory containing the original saves";
    ASSERT_EQ(engine->gameTitle(), title);
    if (title == GameTitle::MM8)
        ASSERT_TRUE(mm8::startupSessionProfile()) << "Use the exact case filter to create an isolated MM8 profile";
    const std::filesystem::path root(directory);
    ASSERT_TRUE(root.is_absolute());
    const auto source = root / name;
    ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::symlink_status(source))) << "Original save file is missing";
    const Blob original = Blob::fromFile(source.string());
    const OriginalSaveState expected = readOriginalSave(original, title);
    ASSERT_FALSE(expected.names.empty());
    ASSERT_FALSE(expected.map.empty());
    const std::string staged = fmt::format("saves/{}", name);
    ASSERT_FALSE(ufs->exists(staged));
    ufs->write(staged, original);

    const auto state = tapes.custom(liveOriginalSave);
    const auto screen = tapes.custom([] { return current_screen_type; });
    const auto loadedSlot = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, name, title));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_EQ(loadedSlot.back(), name);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(state.back(), expected));

    ASSERT_NO_FATAL_FAILURE(saveOriginalCampaignAsNewSlot(game));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    const std::string_view resaved = title == GameTitle::MM8 ? "save000.mm8" : "save001.mm7";
    const std::string resavedPath = fmt::format("saves/{}", resaved);
    ASSERT_TRUE(ufs->exists(resavedPath));
    EXPECT_EQ(loadedSlot.back(), resaved);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(readOriginalSave(ufs->read(resavedPath), title), expected));

    ASSERT_NO_FATAL_FAILURE(loadOriginalSaveThroughMenu(game, resaved, title));
    ASSERT_EQ(screen.back(), SCREEN_GAME);
    EXPECT_EQ(loadedSlot.back(), resaved);
    ASSERT_NO_FATAL_FAILURE(expectOriginalSave(state.back(), expected));
    EXPECT_TRUE(ufs->read(staged).str() == original.str()) << "The original slot changed during import or round-trip";
}

GAME_TEST(MM8OriginalSaves, Autosave) {
    // An original autosave restores its own world and party through the Load menu.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "autosave.dod");
}

GAME_TEST(MM8OriginalSaves, FirstManualSave) {
    // An original manual slot can be continued in a separate Enroth Continuum slot.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "save000.dod");
}

GAME_TEST(MM8OriginalSaves, SecondManualSave) {
    // A second original manual slot restores its own occupied party order and balances.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM8, "save002.dod");
}

GAME_TEST(MM7OriginalSaves, ManualSaveControl) {
    // The MM7 Load menu restores and continues an original manual save.
    exerciseOriginalSave(game, test, tapes, GameTitle::MM7, "save000.mm7");
}
