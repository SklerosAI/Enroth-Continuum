#include <algorithm>
#include <filesystem>
#include <map>
#include <string>

#include "Testing/Game/GameTest.h"

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "GUI/UI/UISaveLoad.h"

#include "Utility/Memory/Blob.h"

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
    test.startTaping();
    game.tick();
    engine->config->gameplay.FixMM8QuarantineDamagedSaves.setValue(false);
    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    EXPECT_EQ(files.back().at("save001.mm8"), truncated);
    EXPECT_EQ(files.back().at("save002.mm8"), truncated);
    EXPECT_TRUE(retained.back().empty());
    engine->config->gameplay.FixMM8QuarantineDamagedSaves.setValue(true);
    ASSERT_NO_FATAL_FAILURE(openLoad(game));
    EXPECT_FALSE(files.back().contains("save001.mm8"));
    EXPECT_FALSE(files.back().contains("save002.mm8"));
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
}
