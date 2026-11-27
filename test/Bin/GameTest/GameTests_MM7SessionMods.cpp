#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "Utility/ScopeGuard.h"

#include "MM6SideQuests.h"

class SessionModsEnvironment {
 public:
    explicit SessionModsEnvironment(const char *enabled) {
        for (const char *key : {"ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY", "ENROTH_MM7_ALL_ARTIFACTS_STORAGE",
                                "ENROTH_MM7_CHEST_REROLL", "ENROTH_MM7_MONSTER_LOOT_REROLL", "ENROTH_MM7_DRAGOON_CLASS"})
            set(key, enabled);
    }

    ~SessionModsEnvironment() {
        for (const auto &[key, value] : _original) {
            if (value)
                ::setenv(key.c_str(), value->c_str(), 1);
            else
                ::unsetenv(key.c_str());
        }
    }

    void set(const char *key, const char *value) {
        if (!_original.contains(key)) {
            const char *before = std::getenv(key);
            _original.emplace(key, before ? std::optional<std::string>(before) : std::nullopt);
        }
        ::setenv(key, value, 1);
    }

 private:
    std::map<std::string, std::optional<std::string>> _original;
};

static void openSessionMods(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2); // Pause-menu input is handled after its first draw.
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
}

GAME_TEST(MM7SessionMods, ReadOnlyStatusAndBackEscapeKeepPauseState) {
    SessionModsEnvironment environment("0");
    game.startNewGame();
    auto texts = tapes.allGUIWindowsText();
    auto screens = tapes.screen();
    auto gold = tapes.gold();
    auto items = tapes.totalItemCount();
    auto fortune = tapes.config(engine->config->gameplay.MonsterLootRerollInGame);
    test.startTaping();
    game.tick();

    openSessionMods(game);
    ASSERT_TRUE(gameTimer->isPaused());
    auto pausedTime = tapes.time();
    game.pressAndReleaseButton(BUTTON_LEFT, 200, 190);
    game.tick(10);
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_TRUE(gameTimer->isPaused());
    EXPECT_EQ(pausedTime.size(), 1u);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_TRUE(gameTimer->isPaused());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_FALSE(gameTimer->isPaused());

    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_MENU, SCREEN_OPTIONS, SCREEN_MENU, SCREEN_OPTIONS, SCREEN_MENU, SCREEN_GAME));
    EXPECT_EQ(gold.size(), 1u);
    EXPECT_EQ(items.size(), 1u);
    EXPECT_EQ(fortune.size(), 1u);
    for (std::string_view row : {"Fresh vendor stock: Off", "All Artifacts + Storage: Off", "Fortune's Turn: Off", "Dragoon class: Off"})
        EXPECT_CONTAINS(texts.flatten(), std::string(row));
}

GAME_TEST(MM7SessionMods, EffectiveFlagsIncludeTheFortuneCheckboxAndLegacyChestMode) {
    SessionModsEnvironment environment("1");
    game.startNewGame();
    engine->config->gameplay.MonsterLootRerollInGame.setValue(true);
    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    openSessionMods(game);
    for (std::string_view row : {"Fresh vendor stock: On", "All Artifacts + Storage: On", "Fortune's Turn: Chest + other rewards", "Dragoon class: On"})
        EXPECT_CONTAINS(texts.back(), std::string(row));

    engine->config->gameplay.MonsterLootRerollInGame.setValue(false);
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Fortune's Turn: Chest only");
    environment.set("ENROTH_MM7_MONSTER_LOOT_REROLL", "0");
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Fortune's Turn: Chest only");
    environment.set("ENROTH_MM7_CHEST_REROLL", "0");
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Fortune's Turn: Off");
}

GAME_TEST(MM7SessionMods, ArmorCountIncludesOnlyAnAcceptedWholeFile) {
    SessionModsEnvironment environment("0");
    std::string pattern = (std::filesystem::temp_directory_path() / "mm7-session-mods-XXXXXX").string();
    char *created = ::mkdtemp(pattern.data());
    ASSERT_NE(created, nullptr);
    const std::filesystem::path directory(created);
    auto files = ScopeGuard([&] { std::filesystem::remove_all(directory); });
    auto original = std::make_unique<ItemTable>(*pItemTable);
    auto table = ScopeGuard([&] { *pItemTable = std::move(*original); });
    environment.set("ENROTH_MM7_MOD_DIR", created);
    game.startNewGame();

    std::vector<ItemId> armor;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_ARMOUR)
            armor.push_back(id);
        if (armor.size() == 2)
            break;
    }
    ASSERT_EQ(armor.size(), 2u);
    const std::string first = std::to_string(std::to_underlying(armor[0])) + "\t17\t3\n";
    std::ofstream(directory / "armor.tsv") << first << "invalid\n";
    pItemTable->ApplyPrivateArmorOverrides();
    EXPECT_EQ(pItemTable->privateArmorOverrideCount(), 0);
    EXPECT_EQ(pItemTable->items[armor[0]].damageDice, original->items[armor[0]].damageDice);

    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    openSessionMods(game);
    EXPECT_CONTAINS(texts.flatten(), "Armor AC overrides: 0 loaded");
    std::ofstream(directory / "armor.tsv") << first << std::to_underlying(armor[1]) << "\t19\t4\n";
    pItemTable->ApplyPrivateArmorOverrides();
    game.tick();
    EXPECT_EQ(pItemTable->items[armor[0]].damageDice, 17);
    EXPECT_EQ(pItemTable->items[armor[1]].damageMod, 4);
    EXPECT_CONTAINS(texts.flatten(), "Armor AC overrides: 2 loaded");
}

GAME_TEST(MM6SessionMods, MM7StatusPanelIsAbsent) {
    SessionModsEnvironment environment("1");
    startMM6SideQuestGame(game);
    auto texts = tapes.allGUIWindowsText();
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    EXPECT_EQ(pGUIWindow_CurrentMenu->vButtons.size(), 6u);
    EXPECT_FALSE(std::ranges::any_of(pGUIWindow_CurrentMenu->vButtons, [](const GUIButton *button) {
        return button->id == "GameMenu_SessionMods";
    }));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_MENU, SCREEN_GAME));
    EXPECT_FALSE(texts.flatten().contains("Session mods"));
    EXPECT_FALSE(gameTimer->isPaused());
}
