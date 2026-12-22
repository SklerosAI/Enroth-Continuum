#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/ChestTable.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Utility/Streams/BlobInputStream.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/Streams/MemoryInputStream.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Format.h"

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

static constexpr std::array mm8LaunchFlags = {"ENROTH_MM8_ALL_ARTIFACTS", "ENROTH_MM8_STORAGE", "ENROTH_MM8_CHEST_REROLL",
    "ENROTH_MM8_MONSTER_LOOT_REROLL", "ENROTH_MM8_DRAGOON_CLASS", "ENROTH_MM8_ENHANCED_MINOTAUR",
    "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY", "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE", "ENROTH_MM8_PRIVATE_PORTRAITS",
    "ENROTH_MM8_ARMOR_OVERRIDES"};

static bool fortuneSwitchesShown() {
    return std::ranges::any_of(pPrimaryWindow->vButtons, [](const GUIButton *button) {
        return button->id == "MonsterLoot_InGameToggle" || button->id == "OtherLoot_InGameToggle";
    });
}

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
    for (std::string_view row : {"Fresh vendor stock: Off", "All Artifacts + Storage: Off", "Monster loot rerolls: Off", "Chests & other loot: Off", "Dragoon class: Off"})
        EXPECT_CONTAINS(texts.flatten(), std::string(row));
}

GAME_TEST(MM7SessionMods, EffectiveFlagsIncludeTheFortuneCheckboxAndLegacyChestMode) {
    SessionModsEnvironment environment("1");
    game.startNewGame();
    engine->config->gameplay.MonsterLootRerollInGame.setValue(true);
    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    openSessionMods(game);
    for (std::string_view row : {"Fresh vendor stock: On", "All Artifacts + Storage: On", "Monster loot rerolls: On", "Chests & other loot: On", "Dragoon class: On"})
        EXPECT_CONTAINS(texts.back(), std::string(row));

    engine->config->gameplay.MonsterLootRerollInGame.setValue(false);
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Monster loot rerolls: Off");
    EXPECT_CONTAINS(texts.back(), "Chests & other loot: On");
    environment.set("ENROTH_MM7_MONSTER_LOOT_REROLL", "0");
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Monster loot rerolls: Off");
    EXPECT_CONTAINS(texts.back(), "Chests & other loot: On");
    environment.set("ENROTH_MM7_CHEST_REROLL", "0");
    game.tick();
    EXPECT_CONTAINS(texts.back(), "Monster loot rerolls: Off");
    EXPECT_CONTAINS(texts.back(), "Chests & other loot: Off");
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

GAME_TEST(MM7SessionMods, MM8LaunchFlagsChangeNothingInMM7) {
    // MM8's launch flags should leave an MM7 session without its own flags as it is. Session mods should report every
    // MM7 mod off and offer no item storage, and the HUD should show no Fortune's Turn switches.
    SessionModsEnvironment environment("0");
    for (const char *key : mm8LaunchFlags)
        environment.set(key, "1");
    game.startNewGame();
    auto texts = tapes.allGUIWindowsText();
    auto switches = tapes.custom([] { return fortuneSwitchesShown(); });
    test.startTaping();
    game.tick();

    openSessionMods(game);
    const auto &buttons = pGUIWindow_CurrentMenu->vButtons;
    EXPECT_EQ(std::ranges::find(buttons, "SessionMods_Storage", &GUIButton::id), buttons.end());
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    test.stopTaping();

    EXPECT_EQ(switches, tape(false));
    for (std::string_view row : {"Fresh vendor stock: Off", "All Artifacts + Storage: Off", "Monster loot rerolls: Off", "Chests & other loot: Off", "Dragoon class: Off"})
        EXPECT_CONTAINS(texts.flatten(), std::string(row));
    EXPECT_MISSES(texts.flatten(), std::string("Active in this MM8 session"));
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

GAME_TEST(MM6SessionMods, MM8LaunchFlagsChangeNothingInMM6) {
    // MM8's launch flags should leave an MM6 session without its own flags as it is. The pause menu should have no
    // Session mods button, and the HUD should show no Fortune's Turn switches.
    SessionModsEnvironment environment("0");
    for (const char *key : {"ENROTH_MM6_ALL_ARTIFACTS", "ENROTH_MM6_CHEST_REROLL", "ENROTH_MM6_MONSTER_LOOT_REROLL"})
        environment.set(key, "0");
    for (const char *key : mm8LaunchFlags)
        environment.set(key, "1");
    startMM6SideQuestGame(game);
    auto screens = tapes.screen();
    auto switches = tapes.custom([] { return fortuneSwitchesShown(); });
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    const auto &buttons = pGUIWindow_CurrentMenu->vButtons;
    EXPECT_EQ(std::ranges::find(buttons, "GameMenu_SessionMods", &GUIButton::id), buttons.end());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    test.stopTaping();

    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_MENU, SCREEN_GAME));
    EXPECT_EQ(switches, tape(false));
}

GAME_TEST(MM7FortuneControls, CompactCheckboxesStayIndependent) {
    SessionModsEnvironment environment("0");
    environment.set("ENROTH_MM7_MONSTER_LOOT_REROLL", "1");
    environment.set("ENROTH_MM7_CHEST_REROLL", "1");
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());
    Actor &actor = pActors[0];
    actor.aiState = Dead;
    actor.attributes &= ~ACTOR_HAS_ITEM;
    actor.carriedItemId = ITEM_NULL;
    for (Item &item : actor.items)
        item.Reset();
    actor.monsterInfo.goldDiceRolls = actor.monsterInfo.goldDiceSides = 1;
    Chest &chest = vChests[0];
    chest.chestTypeId = 0;
    chest.inventory = ChestInventory(chestTable[0].size);
    chest.inventory.stash(Item(ITEM_RANDOM_LEVEL_4));
    GenerateItemsInChest();
    Chest::PlaceItems(0);
    auto texts = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int state : {3, 2, 0, 1, 3}) {
        const bool monsters = state & 1;
        const bool others = state & 2;
        if (engine->config->gameplay.MonsterLootRerollInGame.value() != monsters) {
            game.pressGuiButton("MonsterLoot_InGameToggle");
            game.tick();
        }
        if (engine->config->gameplay.OtherLootRerollInGame.value() != others) {
            game.pressGuiButton("OtherLoot_InGameToggle");
            game.tick();
        }
        game.tick();
        const auto hasQuad = [&](Pointi point) {
            return std::ranges::any_of(quads.back(), [point](const DrawnQuad &quad) { return quad.position == point; });
        };
        EXPECT_EQ(hasQuad({17, 455}), monsters); // Upper-right X belongs to the skull.
        EXPECT_EQ(hasQuad({17, 468}), others); // Lower-right X belongs to the chest.
        EXPECT_TRUE(hasQuad({4, 457})); // Skull outline.
        EXPECT_FALSE(hasQuad({5, 457})); // Skull eye socket.
        EXPECT_TRUE(hasQuad({5, 470})); // Chest lid, unlike the skull's hollow eye.
        EXPECT_EQ(actor.canRerollLoot(), monsters);
        EXPECT_EQ(Chest::canReroll(0), others);
        EXPECT_EQ(otherLootRerollSwitchedOn(), others);
        beginClickedLootCapture();
        EXPECT_EQ(captureClickedRandomLoot(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_ANY), others);
        finishClickedLootCapture();
        EXPECT_EQ(monsterLootPopupOpen(), others);
        if (others) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    const auto labels = texts.flatten().map([](const DrawnText &text) { return text.text; });
    EXPECT_FALSE(labels.contains("Monster loot"));
    EXPECT_FALSE(labels.contains("Chests & other loot"));
    for (int row = 0; row < 2; ++row) {
        const std::string_view id = row == 0 ? "MonsterLoot_InGameToggle" : "OtherLoot_InGameToggle";
        auto button = std::ranges::find(pPrimaryWindow->vButtons, id, &GUIButton::id);
        ASSERT_NE(button, pPrimaryWindow->vButtons.end());
        EXPECT_TRUE((*button)->label.contains(row == 0 ? "corpse" : "chests"));
        EXPECT_EQ((*button)->rect, Recti(2, 453 + row * 13, 25, 12));
        EXPECT_LE((*button)->rect.x + (*button)->rect.w, 28);
        EXPECT_LE((*button)->rect.y + (*button)->rect.h, 480);
    }
}

GAME_TEST(MM7FortuneControls, ChestOnlyLaunchTooltipNamesOnlyChests) {
    // The other loot checkbox of a chest-only launch promised bookshelf, random reward, bounty, ore and enchantment
    // rerolls that never happened.
    SessionModsEnvironment environment("0");
    environment.set("ENROTH_MM7_CHEST_REROLL", "1");
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    for (bool monsters : {false, true}) {
        SCOPED_TRACE(fmt::format("monsters={}", monsters));
        environment.set("ENROTH_MM7_MONSTER_LOOT_REROLL", monsters ? "1" : "0");
        game.tick();
        auto button = std::ranges::find(pPrimaryWindow->vButtons, "OtherLoot_InGameToggle", &GUIButton::id);
        ASSERT_NE(button, pPrimaryWindow->vButtons.end());
        EXPECT_TRUE((*button)->label.contains("chests"));
        EXPECT_EQ((*button)->label.contains("random rewards"), monsters);
        EXPECT_EQ(otherLootRerollSwitchedOn(), monsters);
    }
}

GAME_TEST(MM7FortuneConfig, IndependentStatesRoundTripWithoutTouchingTheOtherTitle) {
    for (int state = 0; state < 4; ++state) {
        GameConfig before;
        before.gameplay.MonsterLootRerollInGame.setValue(state & 1);
        before.gameplay.OtherLootRerollInGame.setValue(state & 2);
        before.gameplay.MM6MonsterLootRerollInGame.setValue(!(state & 1));
        before.gameplay.MM6OtherLootRerollInGame.setValue(!(state & 2));
        before.gameplay.MM8MonsterLootRerollInGame.setValue(state & 2); // Swapped bits, so across the states no title's pair follows another's.
        before.gameplay.MM8OtherLootRerollInGame.setValue(state & 1);
        Blob saved;
        BlobOutputStream output(&saved);
        before.save(&output);
        output.close();
        GameConfig after;
        BlobInputStream input(saved);
        after.load(&input);
        EXPECT_EQ(after.gameplay.MonsterLootRerollInGame.value(), static_cast<bool>(state & 1));
        EXPECT_EQ(after.gameplay.OtherLootRerollInGame.value(), static_cast<bool>(state & 2));
        EXPECT_EQ(after.gameplay.MM6MonsterLootRerollInGame.value(), !(state & 1));
        EXPECT_EQ(after.gameplay.MM6OtherLootRerollInGame.value(), !(state & 2));
        EXPECT_EQ(after.gameplay.MM8MonsterLootRerollInGame.value(), static_cast<bool>(state & 2));
        EXPECT_EQ(after.gameplay.MM8OtherLootRerollInGame.value(), static_cast<bool>(state & 1));
    }
}

GAME_TEST(MM7FortuneConfig, ExistingMonsterPreferencesKeepChestDefaultsAvailable) {
    GameConfig config;
    const std::string old = "[gameplay]\nmm6_monster_loot_reroll_in_game = false\nmm7_monster_loot_reroll_in_game = false\n";
    MemoryInputStream input(old.data(), old.size());
    config.load(&input);
    EXPECT_FALSE(config.gameplay.MM6MonsterLootRerollInGame.value());
    EXPECT_FALSE(config.gameplay.MonsterLootRerollInGame.value());
    EXPECT_TRUE(config.gameplay.MM6OtherLootRerollInGame.value());
    EXPECT_TRUE(config.gameplay.OtherLootRerollInGame.value());
}
