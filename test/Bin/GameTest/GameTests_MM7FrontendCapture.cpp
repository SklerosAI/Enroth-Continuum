#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/FileSystem/Interface/FileSystem.h"

#include "OffscreenCaptureForTest.h"

namespace {

void pressMenuMessage(EngineController &game, UIMessageType message) {
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    auto button = std::ranges::find_if(pGUIWindow_CurrentMenu->vButtons, [message](const GUIButton *button) {
        return button->msg == message;
    });
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    const Recti rect = (*button)->rect;
    game.pressAndReleaseButton(BUTTON_LEFT, rect.x + rect.w / 2, rect.y + rect.h / 2);
    game.tick(2);
}

}  // namespace

GAME_TEST(MM7FrontendCapture, DISABLED_MenusCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_FALSE(window->isMouseRelative());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_EQ(ufs->displayPath(""), "ramfs://");
    const char *capturePath = std::getenv("MM7_FRONTEND_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));
    namespace fs = std::filesystem;
    const fs::path destination(capturePath);
    const fs::path parent = destination.parent_path();
    ASSERT_EQ(fs::canonical(parent), parent);
    ASSERT_EQ(parent.parent_path(), fs::path("/private/tmp"));
    ASSERT_TRUE(parent.filename().string().starts_with("mm7-frontend-capture-"));
    ASSERT_EQ(fs::status(parent).permissions() & fs::perms::mask, fs::perms::owner_all);
    ASSERT_FALSE(fs::exists(destination));
    ASSERT_FALSE(fs::is_symlink(fs::symlink_status(destination)));

    auto capture = [&](std::string_view suffix, bool world) {
        SCOPED_TRACE(suffix);
        const GameState state = uGameState;
        const ScreenType screen = current_screen_type;
        const MenuType menu = GetCurrentMenuID();
        RgbaImage frame;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            if (world) {
                render->BeginScene2D();
                engine->DrawGUI();
                GUI_UpdateWindows();
            } else {
                render->BeginScene2D();
                GUI_UpdateWindows();
            }
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
        ASSERT_EQ(uGameState, state);
        ASSERT_EQ(current_screen_type, screen);
        ASSERT_EQ(GetCurrentMenuID(), menu);
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_FALSE(window->isMouseRelative());
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        ASSERT_TRUE(std::ranges::any_of(frame.pixels(), [&](Color pixel) { return pixel != frame.pixels().front(); }));
        const fs::path file = parent / (destination.stem().string() + "-" + std::string(suffix) + ".png");
        ASSERT_FALSE(fs::exists(file));
        ASSERT_FALSE(fs::is_symlink(fs::symlink_status(file)));
        const std::string target = file.string();
        writeOffscreenCapture(target.c_str(), frame);
    };

    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    game.hoverGuiButton("MainMenu_NewGame");
    game.tick(4);
    capture("title", false);
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    capture("party-creation", false);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);

    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    capture("escape", true);
    pressMenuMessage(game, UIMSG_Game_OpenOptionsDialog);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    capture("options", true);
    pressMenuMessage(game, UIMSG_OpenVideoOptions);
    ASSERT_EQ(current_screen_type, SCREEN_VIDEO_OPTIONS);
    capture("video", true);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    pressMenuMessage(game, UIMSG_Game_OpenOptionsDialog);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    pressMenuMessage(game, UIMSG_OpenKeyMappingOptions);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    capture("keybindings", true);

    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    capture("save", true);
    game.pressGuiButton("SaveMenu_Slot0");
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(2); // The new slot asks for a name before writing.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(10);
    ASSERT_TRUE(ufs->exists("saves/save000.mm7")); // Only the in-memory user filesystem is used.
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(4); // The constructor presents a reading frame before constructing its slots/buttons.
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LOAD);
    ASSERT_FALSE(saveLoadMenu()->slots().empty());
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(4);
    ASSERT_TRUE(saveLoadMenu()->hasSelectedSlot());
    ASSERT_FALSE(saveLoadMenu()->selectedSlot().header.name.empty());
    ASSERT_FALSE(saveLoadMenu()->selectedSlot().fileName.empty());
    ASSERT_NE(saveLoadMenu()->selectedSlot().thumbnail, nullptr);
    capture("load", true);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    capture("rest", true);
    game.goToGame();
    ASSERT_EQ(ufs->displayPath(""), "ramfs://");
    ASSERT_FALSE(window->isVisible());
}
