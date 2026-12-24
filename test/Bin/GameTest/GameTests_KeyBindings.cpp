#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <numbers>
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
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIRest.h"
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

static void standFacing(EngineController &game, int event) {
    // Stands the party in front of the face that runs the event, facing it.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            if (indoor && !pIndoor->GetSector(stand))
                continue;
            const int yaw = std::lround(std::atan2(-side * normal.y, -side * normal.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            return;
        }
    }
    FAIL() << "No face runs event " << event;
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

GAME_TEST(MM8KeyBindings, ReboundQuestKeyOnPageOneOpensTheQuestBook) {
    // A key rebound on the first page of the MM8 Controls screen opens its book in the world, and the old key no longer does.
    MM_AT_SCOPE_EXIT(engine->config->keybindings.Quest.setValue(PlatformKey::KEY_Q));
    createControlsParty(game);
    openControls(game);
    auto screen = tapes.screen();
    auto key = tapes.config(engine->config->keybindings.Quest);
    test.startTaping();
    game.tick();
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Page1");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Row13"); // Quests.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F13);
    game.tick(2);
    game.pressGuiButton("KeyBinding_Resume");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F13);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(key, tape(PlatformKey::KEY_Q, PlatformKey::KEY_F13));
    EXPECT_EQ(screen, tape(SCREEN_KEYBOARD_OPTIONS, SCREEN_MENU, SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
}

GAME_TEST(MM8KeyBindings, RestWindowKeysWaitAndRestLikeTheirButtons) {
    // In the MM8 rest window M waits five minutes, H an hour, D until dawn and R rests for eight hours on a meal, and
    // M doesn't open the map book behind it.
    createControlsParty(game);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    ASSERT_GT(foodRequiredToRest, 0);
    auto screen = tapes.screen();
    auto food = tapes.food();
    auto restEnd = tapes.custom([] { return pParty->GetPlayingTime() + remainingRestTime; });
    test.startTaping();
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_M, PlatformKey::KEY_H, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int frame = 0; frame < 100 && remainingRestTime; ++frame)
            game.tick(); // The wait runs out.
    }
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    test.stopTaping();
    ASSERT_EQ(restEnd.size(), 5);
    EXPECT_EQ(restEnd, tape(restEnd[0], restEnd[0] + Duration::fromMinutes(5), restEnd[0] + Duration::fromMinutes(65), restEnd[3],
                            restEnd[3] + Duration::fromHours(8)));
    EXPECT_EQ(restEnd[3].toCivilTime().hour, 5);
    EXPECT_EQ(restEnd[3].toCivilTime().minute, 0);
    EXPECT_EQ(food, tape(food.front(), food.front() - 1, food.front() - 1 - foodRequiredToRest)); // The dawn wait passes 3 am, where a party that hasn't slept eats.
    EXPECT_EQ(screen, tape(SCREEN_REST));
}

GAME_TEST(MM8KeyBindings, TransitionKeysStayOrEnterAtADungeonDoor) {
    // At an MM8 dungeon door N keeps the party outside and Y takes it in, instead of opening the notes book or yelling.
    createControlsParty(game);
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_NO_FATAL_FAILURE(standFacing(game, 501)); // The island's temple door.
    auto map = tapes.map();
    auto screen = tapes.screen();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_N, PlatformKey::KEY_Y}) {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        game.pressAndReleaseKey(key);
        if (key == PlatformKey::KEY_Y)
            game.skipLoadingScreen();
        else
            game.tick();
    }
    test.stopTaping();
    EXPECT_EQ(map, tape(island, pMapTable->GetMapInfo("d05.blv")));
    EXPECT_EQ(screen.count(SCREEN_INPUT_BLV), 2);
    EXPECT_EQ(screen.back(), SCREEN_NPC_DIALOGUE); // The Abandoned Temple's priest greets the party.
    EXPECT_MISSES(screen, SCREEN_BOOKS);
    EXPECT_MISSES(speeches.flatten(), SPEECH_YELL);
}

GAME_TEST(MM8KeyBindings, YellKeyMakesTheActiveCharacterYell) {
    // In the MM8 world Y makes the active character yell.
    createControlsParty(game);
    auto screen = tapes.screen();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_Y);
    game.tick();
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_YELL));
    EXPECT_EQ(screen, tape(SCREEN_GAME));
}

GAME_TEST(MM8KeyBindings, StrafeKeysStepSidewaysWithoutTurning) {
    // In the MM8 world [ steps the party to its left and ] to its right, without turning it or moving it forward.
    createControlsParty(game);
    for (const auto &[key, side] : {std::pair(PlatformKey::KEY_LEFTBRACKET, 1), std::pair(PlatformKey::KEY_RIGHTBRACKET, -1)}) {
        SCOPED_TRACE(side);
        auto position = tapes.custom([] { return pParty->pos.xy(); });
        auto yaw = tapes.custom([] { return pParty->_viewYaw; });
        test.startTaping();
        game.tick();
        game.pressKey(key);
        game.tick();
        game.releaseKey(key);
        game.tick();
        test.stopTaping();
        ASSERT_EQ(yaw.size(), 1);
        const float angle = 2 * std::numbers::pi_v<float> * yaw.front() / 2048;
        const Vec2f step = position.back() - position.front();
        EXPECT_NEAR(std::cos(angle) * step.x + std::sin(angle) * step.y, 0, 2);
        EXPECT_GT(side * (std::cos(angle) * step.y - std::sin(angle) * step.x), 0);
    }
}

GAME_TEST(MM8KeyBindings, ZoomKeysZoomTheMinimapInAndOut) {
    // In the MM8 world the plus and minus keys zoom the minimap like its map buttons.
    createControlsParty(game);
    auto zoom = tapes.custom([] { return viewparams->uMinimapZoom; });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ADD);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_SUBTRACT);
    game.tick();
    EXPECT_EQ(zoom, tape(512, 1024, 512));
}

GAME_TEST(MM8KeyBindings, PauseMenuNewGameKeyAsksThenOpensPartyCreation) {
    // The first N in the MM8 pause menu asks for confirmation and the second one starts a new party.
    createControlsParty(game);
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_ESCAPE, PlatformKey::KEY_N}) {
        game.pressAndReleaseKey(key);
        game.tick(2); // Pause-menu messages are handled after their first draw.
    }
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    for (int frame = 0; frame < 20 && current_screen_type != SCREEN_PARTY_CREATION; ++frame)
        game.tick(); // The game is torn down and party creation opens.
    test.stopTaping();
    EXPECT_CONTAINS(status, localization->str(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_START_A_NEW));
    EXPECT_EQ(screen.frontBack(), tape(SCREEN_GAME, SCREEN_PARTY_CREATION));
    EXPECT_CONTAINS(screen, SCREEN_MENU);
}

GAME_TEST(MM8KeyBindings, PauseMenuQuitKeyAsksThenReturnsToTheMainMenu) {
    // The first Q in the MM8 pause menu asks for confirmation and the second one quits to the main menu.
    createControlsParty(game);
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_ESCAPE, PlatformKey::KEY_Q}) {
        game.pressAndReleaseKey(key);
        game.tick(2); // Pause-menu messages are handled after their first draw.
    }
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    for (int frame = 0; frame < 20 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick(); // The game is torn down and the main menu opens.
    test.stopTaping();
    EXPECT_CONTAINS(status, localization->str(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_QUIT));
    EXPECT_EQ(menu, tape(MENU_NONE, MENU_MAIN));
}

GAME_TEST(MM8KeyBindings, MainMenuKeysOpenCreditsAndPartyCreation) {
    // On the MM8 main menu L stays put without a session profile, C opens the credits, Escape leaves them and N opens
    // party creation.
    auto screen = tapes.screen();
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_L);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    for (int frame = 0; frame < 10 && current_screen_type != SCREEN_CREATORS; ++frame)
        game.tick(); // The main menu hands over to the credits.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 10 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick(); // The credits hand back to the main menu.
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    for (int frame = 0; frame < 10 && current_screen_type != SCREEN_PARTY_CREATION; ++frame)
        game.tick(); // The main menu hands over to party creation.
    test.stopTaping();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CREATORS, SCREEN_GAME, SCREEN_PARTY_CREATION));
    EXPECT_MISSES(menu, MENU_SAVELOAD);
}

static void checkCreditsScrollRate(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool supportsTimedScroll) {
    const bool original = engine->config->gameplay.FixCreditsScrollRate.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixCreditsScrollRate.setValue(original));
    constexpr std::array cases = {std::pair{100, true}, std::pair{20, true}, std::pair{100, false}, std::pair{20, false}};
    for (const auto &[frameMs, fixed] : cases) {
        SCOPED_TRACE(frameMs);
        SCOPED_TRACE(fixed);
        test.prepareForNextTest(frameMs, RANDOM_ENGINE_MERSENNE_TWISTER);
        engine->config->gameplay.FixCreditsScrollRate.setValue(fixed);
        auto screen = tapes.screen();
        auto quads = tapes.hudQuads();
        test.startTaping();
        game.tick();
        game.pressGuiButton("MainMenu_Credits");
        for (int frame = 0; frame < 10 && current_screen_type != SCREEN_CREATORS; ++frame)
            game.tick();
        ASSERT_EQ(screen.back(), SCREEN_CREATORS);

        const bool timed = supportsTimedScroll && fixed;
        game.tick(timed ? 400 / frameMs : 3);
        const auto drawn = quads.flatten();
        EXPECT_CONTAINS(drawn, (DrawnQuad{"mm6title.pcx", {0, 0}}));
        const auto positions = drawn.filter([](const DrawnQuad &quad) { return quad.texture.empty() && quad.position.x == 389; })
            .map([](const DrawnQuad &quad) { return quad.position.y; });
        ASSERT_FALSE(positions.empty());
        if (timed)
            EXPECT_EQ(positions.frontBack(), tape(19, 13));
        else
            EXPECT_EQ(positions, tape(19, 18, 17, 16));

        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        for (int frame = 0; frame < 10 && GetCurrentMenuID() != MENU_MAIN; ++frame)
            game.tick();
        test.stopTaping();
        EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CREATORS, SCREEN_GAME));
    }
}

GAME_TEST(MM7KeyBindings, CreditsAdvanceByTheNativePixelPerFrame) {
    // MM7 credits should advance by one pixel per frame at either frame rate.
    checkCreditsScrollRate(game, test, tapes, false);
}

GAME_TEST(MM8KeyBindings, CreditsScrollAtTheSamePaceAcrossFrameRates) {
    // Credits scrolled faster when the renderer drew more frames per second.
    checkCreditsScrollRate(game, test, tapes, true);
}

GAME_TEST(MM8KeyBindings, CreationRoomStaysStillWhileTheNameCaretBlinks) {
    // The creation room and selection ring stay still while the name caret blinks at either frame rate.
    for (int frameMs : {100, 20}) {
        SCOPED_TRACE(frameMs);
        test.prepareForNextTest(frameMs, RANDOM_ENGINE_MERSENNE_TWISTER);
        auto screen = tapes.screen();
        test.startTaping();
        game.tick();
        game.pressGuiButton("MainMenu_NewGame");
        for (int frame = 0; frame < 10 && current_screen_type != SCREEN_PARTY_CREATION; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);

        auto quads = tapes.hudQuads();
        auto texts = tapes.drawnTexts();
        game.tick();
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        int64_t cycleStart = platform->tickCount() / 1000 * 1000;
        if (platform->tickCount() > cycleStart + 400)
            cycleStart += 1000;
        for (const auto &[phase, visible] : {std::pair{400, false}, {800, true}, {1100, false}}) {
            SCOPED_TRACE(phase);
            game.tick(static_cast<int>((cycleStart + phase - platform->tickCount()) / frameMs));
            ASSERT_GT(texts.size(), 0);
            EXPECT_EQ(std::ranges::any_of(texts.back(), [](const DrawnText &text) {
                return text.text == "_" && text.position.y == 77;
            }), visible);
        }
        test.stopTaping();

        EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_PARTY_CREATION));
        const auto room = quads.map([](const AccessibleVector<DrawnQuad> &frame) {
            return frame.filter([](const DrawnQuad &quad) {
                return quad.texture == "makeme.pcx" || quad.texture == "selring" ||
                    (quad.texture.empty() && quad.position == Pointi(4, 160));
            });
        });
        EXPECT_EQ(room.unique(),
            tape(tape(DrawnQuad{"makeme.pcx", {0, 0}}, DrawnQuad{"makeme.pcx", {97, 290}}, DrawnQuad{"", {4, 160}}, DrawnQuad{"selring", {1, 156}})));
    }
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
            if (current_screen_type != SCREEN_CREATORS)
                engine->DrawGUI(); // The credits run from the main menu, where the HUD art isn't loaded.
            GUI_UpdateWindows();
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
        const std::string path = fmt::format("{}-{}.png", destination.substr(0, destination.size() - 4), suffix);
        writeOffscreenCapture(path.c_str(), frame);
    };
    if (engine->gameTitle() == GameTitle::MM8) {
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        for (int frame = 0; frame < 10 && current_screen_type != SCREEN_CREATORS; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_CREATORS);
        game.tick(100); // The credits scroll up from below the panel.
        capture("credits");
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        for (int frame = 0; frame < 10 && GetCurrentMenuID() != MENU_MAIN; ++frame)
            game.tick();
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    }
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
