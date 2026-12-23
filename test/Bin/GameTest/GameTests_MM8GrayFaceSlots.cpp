#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "GUI/UI/UISaveLoad.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

static void waitForSlotScreen(EngineController &game, ScreenType screen) {
    for (int frame = 0; frame < 8 && current_screen_type != screen; ++frame)
        game.tick(); // The menu processes the click and its button animation on separate frames.
    ASSERT_EQ(current_screen_type, screen);
}

static void openSlotMenu(EngineController &game, bool save) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    ASSERT_NO_FATAL_FAILURE(waitForSlotScreen(game, SCREEN_MENU));
    game.pressGuiButton(save ? "GameMenu_SaveGame" : "GameMenu_LoadGame");
    ASSERT_NO_FATAL_FAILURE(waitForSlotScreen(game, save ? SCREEN_SAVEGAME : SCREEN_LOADGAME));
}

static void closeSlotMenu(EngineController &game, bool save) {
    game.pressGuiButton(save ? "SaveMenu_Cancel" : "LoadMenu_Cancel");
    game.tick();
    game.goToGame();
}

static std::string selectedSaveFile() {
    const auto *menu = dynamic_cast<const GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get());
    if (!menu)
        return "<closed>";
    return menu->hasSelectedSlot() ? menu->selectedSlot().fileName : "<empty>";
}

GAME_TEST(MM8CodexUiContracts, DISABLED_SelectionsSurviveCancelScrollingAndAlternatingMenus) {
    // Cancel discarded the highlighted file and its scroll position in the Save and Load menus.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, true));
    game.pressGuiButton("SaveMenu_Save");
    for (int frame = 0; frame < 4 && saveLoadMenu()->keyboard_input_status != WINDOW_INPUT_IN_PROGRESS; ++frame)
        game.tick();
    ASSERT_EQ(saveLoadMenu()->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    ASSERT_NO_FATAL_FAILURE(waitForSlotScreen(game, SCREEN_GAME));

    const auto saves = *mm8::startupSessionProfile() / "saves";
    ASSERT_TRUE(std::filesystem::is_regular_file(saves / "save000.mm8"));
    for (int slot = 1; slot < 12; ++slot)
        ASSERT_TRUE(std::filesystem::copy_file(saves / "save000.mm8", saves / fmt::format("save{:03}.mm8", slot)));

    auto &fix = engine->config->gameplay.FixMM8RememberSaveSlots;
    ASSERT_TRUE(fix.value());
    ScopeGuard restore([&] { fix.setValue(true); });
    auto selected = tapes.custom(selectedSaveFile);
    auto quads = tapes.hudQuads();
    const auto thumbAtBottom = [&] {
        return std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) {
            return ascii::noCaseEquals(quad.texture, "but_thum") && quad.position == Pointi(283, 401);
        });
    };
    const auto selectFromBottom = [&](std::string_view row, std::string_view file) {
        game.pressAndReleaseButton(BUTTON_LEFT, {291, 415});
        for (int frame = 0; frame < 4 && !thumbAtBottom(); ++frame)
            game.tick();
        ASSERT_TRUE(thumbAtBottom());
        game.pressGuiButton(row);
        game.tick();
        for (int frame = 1; frame < 4 && selected.back() != file; ++frame)
            game.tick();
        ASSERT_EQ(selected.back(), file);
    };
    test.startTaping();
    game.tick();
    for (bool remember : {false, true}) {
        fix.setValue(remember);
        ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, true));
        ASSERT_NO_FATAL_FAILURE(selectFromBottom("SaveMenu_Slot8", "save010.mm8"));
        closeSlotMenu(game, true);

        ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, false));
        ASSERT_NO_FATAL_FAILURE(selectFromBottom("LoadMenu_Slot6", "save008.mm8"));
        closeSlotMenu(game, false);

        ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, true));
        EXPECT_EQ(selected.back(), remember ? "save010.mm8" : "save000.mm8");
        EXPECT_EQ(thumbAtBottom(), remember);
        closeSlotMenu(game, true);
        ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, false));
        EXPECT_EQ(selected.back(), remember ? "save008.mm8" : "save000.mm8");
        EXPECT_EQ(thumbAtBottom(), remember);
        closeSlotMenu(game, false);
    }

    ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, true));
    ASSERT_EQ(selected.back(), "save010.mm8");
    game.pressGuiButton("SaveMenu_Save");
    ASSERT_NO_FATAL_FAILURE(waitForSlotScreen(game, SCREEN_GAME));
    ASSERT_NO_FATAL_FAILURE(openSlotMenu(game, false));
    EXPECT_EQ(selected.back(), "save010.mm8");
    closeSlotMenu(game, false);
    test.stopTaping();
}
