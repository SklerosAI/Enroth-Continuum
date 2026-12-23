#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionRng.h"
#include "Engine/Snapshots/MM8SessionSchema.h"

#include "GUI/UI/UISaveLoad.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

namespace {
std::map<std::string, std::string> retainedBytes() {
    std::map<std::string, std::string> result;
    const auto profile = mm8::startupSessionProfile();
    const auto root = *profile / "quarantined-saves";
    if (!std::filesystem::exists(root))
        return result;
    for (const auto &transaction : std::filesystem::directory_iterator(root))
        for (const auto &file : std::filesystem::directory_iterator(transaction.path()))
            if (file.path().extension() == ".mm8" || file.path().extension() == ".bak")
                result.emplace(file.path().filename().string(), std::string(Blob::fromFile(file.path().string()).str()));
    return result;
}

std::map<std::string, unsigned> retainedPermissions() {
    std::map<std::string, unsigned> result;
    const auto root = *mm8::startupSessionProfile() / "quarantined-saves";
    if (!std::filesystem::exists(root))
        return result;
    for (const auto &transaction : std::filesystem::directory_iterator(root))
        for (const auto &file : std::filesystem::directory_iterator(transaction.path()))
            if (file.path().extension() == ".mm8" || file.path().extension() == ".bak")
                result.emplace(file.path().filename().string(), static_cast<unsigned>(file.status().permissions()) & 0777);
    return result;
}

void openLoad(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
}

void writeWithoutOwners(const Blob &source, std::string_view slot, std::initializer_list<std::string_view> missing) {
    MM8SaveEnvelope packet;
    deserialize(source, &packet);
    for (std::string_view owner : missing)
        packet.removeOwnedOptional(owner);
    Blob bytes;
    serialize(packet, &bytes);
    ufs->write(fmt::format("saves/{}", slot), bytes);
}
} // namespace

GAME_TEST(MM8SaveQuarantine, DISABLED_LoadMenuRetainsMalformedFilesAndUsesAValidBackup) {
    // Malformed native containers previously stayed among active save endpoints. All collision fixtures below
    // are derived from an actual UI save in the exact admitted disposable profile.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const std::string healthy(ufs->read("saves/save000.mm8").str());
    ASSERT_GT(healthy.size(), 64);
    const std::string truncated = healthy.substr(0, 64);
    ufs->write("saves/save001.mm8", Blob::fromString(truncated));
    ufs->write("saves/save002.mm8", Blob::fromString(truncated));
    ufs->write("saves/save002.mm8.bak", Blob::fromString(healthy));
    for (const char *file : {"save001.mm8", "save002.mm8"})
        std::filesystem::permissions(*mm8::startupSessionProfile() / "saves" / file,
            std::filesystem::perms::owner_read | std::filesystem::perms::owner_write | std::filesystem::perms::group_read | std::filesystem::perms::others_read);
    auto files = tapes.custom([] { return profileSaveFiles(); });
    auto retained = tapes.custom([] { return retainedBytes(); });
    auto permissions = tapes.custom([] { return retainedPermissions(); });
    auto gold = tapes.gold();
    auto maps = tapes.map();
    auto screens = tapes.screen();
    auto emptySaveSelected = tapes.custom([] {
        const auto *menu = dynamic_cast<const GUIWindow_Save *>(pGUIWindow_CurrentMenu.get());
        return menu && menu->selectedSlot().fileName.empty();
    });
    auto reviewTitle = tapes.custom([] {
        if (const auto *menu = dynamic_cast<const GUIWindow_Load *>(pGUIWindow_CurrentMenu.get()))
            for (const auto &slot : menu->slots())
                if (slot.fileName == "save001.mm8")
                    return slot.header.name;
        return std::string();
    });
    test.startTaping();
    game.tick();
    engine->config->gameplay.FixMM8QuarantineDamagedSaves.setValue(false);
    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    EXPECT_EQ(files.back().at("save001.mm8"), truncated);
    EXPECT_EQ(files.back().at("save002.mm8"), truncated);
    EXPECT_TRUE(retained.back().empty());
    engine->config->gameplay.FixMM8QuarantineDamagedSaves.setValue(true);
    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    ASSERT_FALSE(files.back().contains("save001.mm8"));
    ASSERT_FALSE(files.back().contains("save002.mm8"));
    EXPECT_EQ(files.back().at("save000.mm8"), healthy);
    EXPECT_EQ(files.back().at("save002.mm8.bak"), healthy);
    EXPECT_EQ(retained.back(), (std::map<std::string, std::string>{{"save001.mm8", truncated}, {"save002.mm8", truncated}}));
    EXPECT_EQ(permissions.back(), (std::map<std::string, unsigned>{{"save001.mm8", 0600}, {"save002.mm8", 0600}}));
    const auto &slots = saveLoadMenu()->slots();
    EXPECT_EQ(std::ranges::find(slots, "save001.mm8", &SavegameSlot::fileName), slots.end());
    EXPECT_NE(std::ranges::find(slots, "save002.mm8", &SavegameSlot::fileName), slots.end());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save002.mm8"));
    EXPECT_EQ(files.back().at("save000.mm8"), healthy);
    EXPECT_EQ(files.back().at("save002.mm8.bak"), healthy);
    EXPECT_EQ(retained.back().size(), 2);

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(screens.back(), SCREEN_SAVEGAME);
    const auto &saveSlots = saveLoadMenu()->slots();
    const auto emptySlot = std::ranges::find(saveSlots, std::string_view(), &SavegameSlot::fileName);
    ASSERT_NE(emptySlot, saveSlots.end());
    constexpr int visibleSaveRows = 10;
    const auto row = emptySlot - saveSlots.begin();
    ASSERT_LT(row, visibleSaveRows);
    if (std::ssize(saveSlots) > visibleSaveRows) {
        game.pressAndReleaseButton(BUTTON_LEFT, {291, 225});
        game.tick(2);
    }
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row));
    game.tick(2);
    ASSERT_TRUE(emptySaveSelected.back());
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    for (PlatformKey key : {PlatformKey::KEY_R, PlatformKey::KEY_E, PlatformKey::KEY_C, PlatformKey::KEY_O, PlatformKey::KEY_V,
                           PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_E, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    for (int frame = 0; frame < 8 && screens.back() == SCREEN_SAVEGAME; ++frame)
        game.tick();
    ASSERT_EQ(screens.back(), SCREEN_GAME);

    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    EXPECT_TRUE(ascii::noCaseEquals(reviewTitle.back(), "recovered"));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save001.mm8"));
    EXPECT_EQ(screens.back(), SCREEN_GAME);
    EXPECT_EQ(gold.back(), gold.front());
    EXPECT_EQ(maps.back(), maps.front());
    EXPECT_EQ(files.back().at("save000.mm8"), healthy);
    EXPECT_EQ(files.back().at("save002.mm8.bak"), healthy);
    EXPECT_FALSE(files.back().contains("save002.mm8"));
    EXPECT_FALSE(files.back().contains("save001.mm8.bak"));
    EXPECT_EQ(retained.back(), (std::map<std::string, std::string>{{"save001.mm8", truncated}, {"save002.mm8", truncated}}));
}

GAME_TEST(MM8SaveCompatibility, DISABLED_LoadMenuDistinguishesMissingPortOwners) {
    // An incomplete port continuation must stay out of Load while a native-only copy can enter as an import.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const Blob source = ufs->read("saves/save000.mm8");
    MM8SaveEnvelope legacy;
    deserialize(source, &legacy);
    const auto features = readMM8SessionOwnerFeatures(legacy);
    ASSERT_TRUE(features.requiresFork);
    ASSERT_FALSE(features.requiresCollection);
    ASSERT_FALSE(features.requiresStorage);
    writeWithoutOwners(source, "save001.mm8", {MM8_SESSION_SCHEMA_ENTRY});
    writeWithoutOwners(source, "save002.mm8", {MM8_FORK_STATE_ENTRY});
    writeWithoutOwners(source, "save003.mm8", {MM8_SESSION_SCHEMA_ENTRY, MM8_FORK_STATE_ENTRY});
    writeWithoutOwners(source, "save004.mm8", {MM8_SESSION_SCHEMA_ENTRY, MM8_FORK_STATE_ENTRY, MM8_SESSION_RNG_ENTRY});
    ufs->write("saves/save004.dod", ufs->read("saves/save004.mm8"));
    ufs->write("saves/save005.dod", source);
    ufs->write("saves/save007.dod", Blob::fromString(std::string(source.str().substr(0, 64))));

    deserialize(ufs->read("saves/save003.mm8"), &legacy);
    legacy.upsert(MM8_NATIVE_IMPORT_ENTRY, Blob::fromString(std::string(MM8_NATIVE_IMPORT_VERSION)));
    Blob missingMigratedOwners;
    serialize(legacy, &missingMigratedOwners);
    ufs->write("saves/save006.mm8", missingMigratedOwners);

    const auto files = tapes.custom(profileSaveFiles);
    const auto gold = tapes.gold();
    const auto maps = tapes.map();
    const auto screens = tapes.screen();
    const auto slots = tapes.custom([] {
        std::map<std::string, std::string> result;
        if (const auto *menu = dynamic_cast<const GUIWindow_Load *>(pGUIWindow_CurrentMenu.get()))
            for (const auto &slot : menu->slots())
                result.emplace(slot.fileName, slot.refusal);
        return result;
    });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    for (const char *name : {"save001.mm8", "save002.mm8", "save004.mm8", "save006.mm8"})
        EXPECT_FALSE(slots.back().contains(name)) << name;
    EXPECT_TRUE(files.back().contains("save007.dod"));
    for (const char *name : {"save005.dod", "save007.dod"}) {
        ASSERT_TRUE(slots.back().contains(name)) << name;
        EXPECT_FALSE(slots.back().at(name).empty()) << name;
    }
    for (const char *name : {"save003.mm8", "save004.dod"}) {
        ASSERT_TRUE(slots.back().contains(name));
        ASSERT_TRUE(slots.back().at(name).empty()) << name;
    }
    for (const char *name : {"save003.mm8", "save004.dod"}) {
        ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, name));
        EXPECT_EQ(screens.back(), SCREEN_GAME);
        EXPECT_EQ(gold.back(), gold.front());
        EXPECT_EQ(maps.back(), maps.front());
    }
    EXPECT_TRUE(files.back() == files.front());
}
