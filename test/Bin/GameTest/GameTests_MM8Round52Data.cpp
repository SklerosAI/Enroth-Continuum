#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Io/KeyboardActionMapping.h"

static bool shipsArt(const std::string &name) {
    // Names a drawn image whose art MM8's icons, language, bitmap or sprite archive holds.
    std::string_view source = name;
    constexpr std::string_view paperdoll = "mm8-paperdoll/";
    if (source.starts_with(paperdoll))
        source = source.substr(source.rfind('/') + 1);
    else if (source.empty() || source.contains('/'))
        return true; // Art the engine composes itself.
    ResourceManager *resources = engine->resources();
    return resources->iconSize(source) != Sizei() || resources->localizedIconSize(source) != Sizei() ||
        resources->bitmapSize(source) != Sizei() || resources->hasSprite(source);
}

static std::vector<std::string> missingArt(const TestMultiTape<std::string> &textures) {
    const auto drawn = textures.flatten();
    std::vector<std::string> result;
    for (const std::string &name : std::set<std::string>(drawn.begin(), drawn.end()))
        if (!shipsArt(name))
            result.push_back(name);
    return result;
}

static void pressAction(EngineController &game, InputAction action) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(action));
    game.tick(2); // The world key queues its window for the next frame.
}

GAME_TEST(MM8Round52Data, CharacterScreensAndHouseDialogueDrawOnlyArtMM8Ships) {
    // Inventory, paperdoll, stats, skills, awards and house dialogue draw only images MM8's own archives hold.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto screen = tapes.screen();
    auto tab = tapes.custom([] { return current_screen_type == SCREEN_CHARACTERS ? current_character_screen_window : WINDOW_NULL; });
    auto textures = tapes.hudTextures();
    test.startTaping();
    game.tick();
    pressAction(game, INPUT_ACTION_OPEN_INVENTORY);
    for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_S, PlatformKey::KEY_A, PlatformKey::KEY_ESCAPE}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(1));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1) {
        game.pressGuiButton("House_Npc0");
        game.tick();
    }
    EXPECT_TRUE(screen.contains(SCREEN_CHARACTERS));
    EXPECT_TRUE(screen.contains(SCREEN_HOUSE));
    EXPECT_EQ(tab, tape(WINDOW_NULL, WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS,
                        WINDOW_CHARACTER_AWARDS, WINDOW_NULL));
    EXPECT_TRUE(textures.flatten().contains("fr_inven")); // The inventory backdrop, so the inventory tab was drawn.
    EXPECT_EQ(missingArt(textures), std::vector<std::string>());
}

GAME_TEST(MM8Round52Data, BooksRestAndMenuDrawOnlyArtMM8Ships) {
    // The quest, notes, map and history books, the rest screen and the game menu draw only images MM8's archives hold.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto screen = tapes.screen();
    auto textures = tapes.hudTextures();
    test.startTaping();
    game.tick();
    for (InputAction action : {INPUT_ACTION_OPEN_QUESTS, INPUT_ACTION_OPEN_AUTONOTES, INPUT_ACTION_OPEN_MAP,
                               INPUT_ACTION_OPEN_CALENDAR, INPUT_ACTION_REST}) {
        pressAction(game, action);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_TRUE(screen.contains(SCREEN_BOOKS));
    EXPECT_TRUE(screen.contains(SCREEN_REST));
    EXPECT_TRUE(screen.contains(SCREEN_MENU));
    EXPECT_EQ(missingArt(textures), std::vector<std::string>());
}
