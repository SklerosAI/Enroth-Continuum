#include <array>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformEvents.h"

static void legacyCreationNameControls(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    const auto stats = pParty->pCharacters[0]._stats;
    const auto skills = pParty->pCharacters[0].pActiveSkills;
    const auto clazz = pParty->pCharacters[0].classType;
    const int face = pParty->pCharacters[0].uCurrentFace;
    std::array<std::string, 4> initial;
    for (int index = 0; index < 4; ++index)
        initial[index] = pParty->pCharacters[index].name;
    auto names = tapes.custom([] { return pParty->pCharacters[0].name; });
    test.startTaping();
    game.tick();
    const auto openName = [&] {
        game.pressAndReleaseButton(BUTTON_LEFT, {80, 132}); // First visible name field in both legacy creation panels.
        game.tick(2);
        ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty()); // Legacy mode deliberately starts an empty buffer.
    };
    const auto press = [&](PlatformKey key) {
        game.pressAndReleaseKey(key);
        game.tick();
    };
    ASSERT_NO_FATAL_FAILURE(openName());
    auto text = std::make_unique<PlatformTextInputEvent>();
    text->type = EVENT_TEXT_INPUT;
    text->window = application->window();
    text->text = "ignored";
    game.postEvent(std::move(text));
    game.tick();
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty()); // No SDL character producer is enabled for legacy mode.
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_B, PlatformKey::KEY_C})
        press(key);
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "abc");
    EXPECT_EQ(pParty->pCharacters[0].name, initial[0]);
    for (PlatformKey key : {PlatformKey::KEY_LEFT, PlatformKey::KEY_HOME, PlatformKey::KEY_DELETE})
        press(key);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "abc"); // Native caret semantics are opt-in, not a legacy change.
    press(PlatformKey::KEY_D);
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "abcd");
    press(PlatformKey::KEY_BACKSPACE);
    for (int index = 0; index < 12; ++index)
        press(PlatformKey::KEY_X);
    const std::string accepted = "abc" + std::string(12, 'x');
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), accepted);
    press(PlatformKey::KEY_Z);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), accepted); // Legacy creation retains its fifteen-byte bound.
    press(PlatformKey::KEY_RETURN);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
    EXPECT_EQ(pParty->pCharacters[0].name, accepted);
    EXPECT_EQ(names, tape(initial[0], accepted));
    ASSERT_NO_FATAL_FAILURE(openName());
    press(PlatformKey::KEY_RETURN);
    EXPECT_EQ(pParty->pCharacters[0].name, accepted); // Legacy empty confirmation preserves the old name.
    ASSERT_NO_FATAL_FAILURE(openName());
    for (int index = 0; index < 3; ++index)
        press(PlatformKey::KEY_SPACE);
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "   ");
    press(PlatformKey::KEY_RETURN);
    EXPECT_EQ(pParty->pCharacters[0].name, accepted);
    EXPECT_EQ(pParty->pCharacters[0]._stats, stats);
    EXPECT_EQ(pParty->pCharacters[0].pActiveSkills, skills);
    EXPECT_EQ(pParty->pCharacters[0].classType, clazz);
    EXPECT_EQ(pParty->pCharacters[0].uCurrentFace, face);
    for (int index = 1; index < 4; ++index)
        EXPECT_EQ(pParty->pCharacters[index].name, initial[index]);
    press(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    // Fail safely before another key if the handler retains the retired creation window and its text.
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
}

GAME_TEST(MM7LegacyTextInput, CreationNameKeepsLegacyLimitsAndClearsRetiredOwner) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_NO_FATAL_FAILURE(legacyCreationNameControls(game, test, tapes));
}

GAME_TEST(MM6LegacyTextInput, CreationNameKeepsLegacyLimitsAndClearsRetiredOwner) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NO_FATAL_FAILURE(legacyCreationNameControls(game, test, tapes));
}
