#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Core/Serialization/PlatformKeySerialization.h"
#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "Io/InputEnumFunctions.h"
#include "Io/KeyboardActionMapping.h"
#include "Library/FileSystem/Interface/FileSystem.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Streams/BlobInputStream.h"
#include "Utility/Streams/BlobOutputStream.h"

#include "OffscreenCaptureForTest.h"

extern InputAction currently_selected_action_for_binding;

TEST(MM8OffscreenCapturePaths, AcceptsOnlyNormalizedPngsUnderExplicitRoots) {
    for (const char *path : {
        "/tmp/frame.png", "/private/tmp/session/frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/captures/session/frame.png"})
        EXPECT_TRUE(isOffscreenCapturePath(path)) << path;
    for (const char *path : {
        "", "frame.png", "/tmp/../frame.png", "/private/tmp/./frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/../frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/session/../../frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts//frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/./frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/frame.PNG",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/frame.png/",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts/frame.jpg",
        "/Volumes/EnrothDev/Enroth-Continuum/artifacts-other/frame.png",
        "/Volumes/EnrothDev/Enroth-Continuum/other/frame.png",
        "/Volumes/TB/Enroth-Continuum/artifacts/frame.png",
        "/Volumes/Other/Enroth-Continuum/artifacts/frame.png"})
        EXPECT_FALSE(isOffscreenCapturePath(path)) << path;
}

static void createControlsParty(EngineController &game) {
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoMargaret.setValue(true);
    if (engine->gameTitle() == GameTitle::MM7) {
        game.startNewGame();
        return;
    }
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    if (engine->gameTitle() == GameTitle::MM8) {
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        game.pressGuiButton("PartyCreation_Skill0");
        game.tick();
        game.pressGuiButton("PartyCreation_Skill1");
        game.tick();
        while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
            const int before = CharacterCreation_GetUnspentAttributePointCount();
            for (Attribute stat : allStatAttributes()) {
                game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
                game.tick();
                if (CharacterCreation_GetUnspentAttributePointCount() < before)
                    break;
            }
            ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
        }
    } else {
        for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2,
                                PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4}) {
            game.pressAndReleaseKey(key);
            game.tick();
            for (int skill = 0; skill < 3; ++skill) {
                game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
                game.tick();
            }
            for (int attribute = 0; attribute < 7; ++attribute) {
                for (int point = 0; point < 3; ++point) {
                    game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                    game.tick();
                }
                game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
                game.tick();
            }
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    if (engine->gameTitle() == GameTitle::MM8) {
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void openControls(EngineController &game, bool openKeys = true) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    auto button = std::ranges::find_if(pGUIWindow_CurrentMenu->vButtons, [](const GUIButton *button) {
        return button->msg == UIMSG_Game_OpenOptionsDialog;
    });
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    game.pressAndReleaseButton(BUTTON_LEFT, (*button)->rect.center().x, (*button)->rect.center().y);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    if (!openKeys)
        return;
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
}

static void rebindLookAndFlight(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    createControlsParty(game);
    openControls(game);
    if (engine->gameTitle() == GameTitle::MM8) {
        EXPECT_EQ(game_ui_options_controls[0]->size(), Sizei(640, 480));
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
            if (!button->vTextures.empty())
                for (GraphicsImage *image : button->vTextures)
                    EXPECT_TRUE(image->size().w > 0 && image->size().h > 0);
    }
    // Leaving with a pending key capture must release the old window's input ownership.
    game.pressGuiButton("KeyBinding_Row0");
    game.tick();
    game.pressGuiButton("KeyBinding_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    if (engine->gameTitle() == GameTitle::MM8) {
        EXPECT_EQ(assets->getLocalizedIcon("ControlBG")->size(), Sizei(640, 480));
        for (std::string_view caption : {"bl_Turn", "bl_Sound", "bl_Music", "bl_Voice"})
            EXPECT_EQ(assets->getLocalizedIcon(caption)->size(), Sizei(227, 28));
    }
    EXPECT_EQ(currently_selected_action_for_binding, INPUT_ACTION_INVALID);
    game.pressAndReleaseKey(PlatformKey::KEY_F18);
    game.tick();
    EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    auto labels = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    if (engine->gameTitle() == GameTitle::MM6)
        EXPECT_CONTAINS(labels.flatten(), "Resume game");
    const std::array actions = {INPUT_ACTION_LOOK_UP, INPUT_ACTION_LOOK_DOWN, INPUT_ACTION_FLY_UP, INPUT_ACTION_FLY_DOWN};
    const std::array defaults = {PlatformKey::KEY_PAGEDOWN, PlatformKey::KEY_DELETE, PlatformKey::KEY_PAGEUP, PlatformKey::KEY_INSERT};
    const std::array keys = {PlatformKey::KEY_F13, PlatformKey::KEY_F14, PlatformKey::KEY_F15, PlatformKey::KEY_F16};
    for (size_t i = 0; i < actions.size(); ++i) {
        SCOPED_TRACE(GetDisplayName(actions[i]));
        EXPECT_CONTAINS(labels.flatten(), GetDisplayName(actions[i]));
        EXPECT_EQ(keyboardActionMapping->keyFor(actions[i]), defaults[i]);
        const int row = std::to_underlying(actions[i]) - 14;
        game.pressGuiButton(fmt::format("KeyBinding_Row{}", row));
        game.tick();
        game.pressAndReleaseKey(keys[i]);
        game.tick(2);
    }
    game.pressGuiButton("KeyBinding_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    for (size_t i = 0; i < actions.size(); ++i)
        EXPECT_EQ(keyboardActionMapping->keyFor(actions[i]), keys[i]);
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Row0");
    game.tick();
    game.pressGuiButton("KeyBinding_Resume");
    game.tick(2);
    ASSERT_EQ(current_screen_type, engine->gameTitle() == GameTitle::MM6 ? SCREEN_GAME : SCREEN_MENU);
    EXPECT_EQ(currently_selected_action_for_binding, INPUT_ACTION_INVALID);
    game.pressAndReleaseKey(PlatformKey::KEY_F18);
    game.tick();
    for (size_t i = 0; i < actions.size(); ++i)
        EXPECT_EQ(keyboardActionMapping->keyFor(actions[i]), keys[i]);

    // Exercise the ordinary serialized configuration, using only the test's in-memory user filesystem.
    ASSERT_EQ(ufs->displayPath(""), "ramfs://");
    Blob saved;
    BlobOutputStream output(&saved);
    engine->config->save(&output);
    output.close();
    ufs->write("controls-reload.ini", saved);
    auto reloaded = std::make_shared<GameConfig>();
    BlobInputStream input(ufs->read("controls-reload.ini"));
    reloaded->load(&input);
    Io::KeyboardActionMapping loaded(reloaded);
    for (size_t i = 0; i < actions.size(); ++i) {
        EXPECT_EQ(loaded.keyFor(actions[i]), keys[i]);
        EXPECT_FALSE(loaded.isBound(actions[i], defaults[i]));
    }

    // Reopening displays committed values. Default restores all four original keys.
    if (current_screen_type != SCREEN_GAME) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    openControls(game);
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    for (size_t i = 0; i < actions.size(); ++i)
        EXPECT_CONTAINS(labels.flatten(), GetDisplayName(keys[i]));
    game.pressGuiButton("KeyBinding_Row6"); // Look Up conflicts with the newly assigned Fly Down.
    game.tick();
    game.pressAndReleaseKey(keys[3]);
    game.tick(2);
    game.pressGuiButton("KeyBinding_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    EXPECT_EQ(keyboardActionMapping->keyFor(actions[0]), keys[0]); // No conflicting map was published.
    game.pressGuiButton("KeyBinding_Default");
    game.tick();
    game.pressGuiButton("KeyBinding_Resume");
    game.tick(2);
    for (size_t i = 0; i < actions.size(); ++i)
        EXPECT_EQ(keyboardActionMapping->keyFor(actions[i]), defaults[i]);
}

GAME_TEST(MM6KeyBindings, LookAndFlightCanBeReboundAndReloaded) {
    rebindLookAndFlight(game, test, tapes);
}

GAME_TEST(MM7KeyBindings, LookAndFlightCanBeReboundAndReloaded) {
    rebindLookAndFlight(game, test, tapes);
}

GAME_TEST(MM8KeyBindings, LookAndFlightCanBeReboundAndReloaded) {
    rebindLookAndFlight(game, test, tapes);
}

GAME_TEST(MM8KeyBindings, ReboundRestKeyOpensRestInTheWorld) {
    // A key rebound on the MM8 Controls page opens its screen in the world, and the old key no longer does.
    MM_AT_SCOPE_EXIT(engine->config->keybindings.Rest.setValue(PlatformKey::KEY_R));
    createControlsParty(game);
    openControls(game);
    auto screen = tapes.screen();
    auto key = tapes.config(engine->config->keybindings.Rest);
    test.startTaping();
    game.tick();
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Row1"); // Rest.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F13);
    game.tick(2);
    game.pressGuiButton("KeyBinding_Resume");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F13);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(key, tape(PlatformKey::KEY_R, PlatformKey::KEY_F13));
    EXPECT_EQ(screen, tape(SCREEN_KEYBOARD_OPTIONS, SCREEN_MENU, SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
}

static void captureLookAndFlightControls(EngineController &game) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePath = std::getenv("ENROTH_CONTROLS_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));
    const std::string destination(capturePath);
    auto capture = [&](std::string_view suffix) {
        RgbaImage frame;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            render->BeginScene2D();
            engine->DrawGUI();
            GUI_UpdateWindows();
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
        const std::string path = fmt::format("{}-{}.png", destination.substr(0, destination.size() - 4), suffix);
        writeOffscreenCapture(path.c_str(), frame);
    };
    createControlsParty(game);
    openControls(game, false);
    capture("controls");
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    capture("page2");
}

GAME_TEST(MM6KeyBindings, DISABLED_OffscreenCapture) {
    captureLookAndFlightControls(game);
}

GAME_TEST(MM7KeyBindings, DISABLED_OffscreenCapture) {
    captureLookAndFlightControls(game);
}

GAME_TEST(MM8KeyBindings, DISABLED_OffscreenCapture) {
    captureLookAndFlightControls(game);
}
