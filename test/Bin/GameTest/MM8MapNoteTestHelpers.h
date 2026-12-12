#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM8/MM8MapNotes.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/Books/MapBook.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformEvents.h"

#include "Utility/Exception.h"

namespace map_note_test {
inline std::vector<uint8_t> &liveBytes() {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        return pIndoor->mm8MapNotes;
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
        return pOutdoor->mm8MapNotes;
    throw Exception("Map note control requires a loaded indoor/outdoor map");
}

inline void open(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_NE(dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get()), nullptr);
}

inline void begin(EngineController &game, Pointi point = {283, 260}) {
    game.moveMouse(point);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
    const auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->acceptsMM8NoteInput());
}

inline void text(EngineController &game, std::string value, bool replace = true) {
    if (replace) {
        const size_t length = keyboardInputHandler->GetTextInput().size();
        game.pressAndReleaseKey(PlatformKey::KEY_END);
        game.tick();
        for (size_t i = 0; i < length; ++i) {
            game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
            game.tick();
        }
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
    }
    auto event = std::make_unique<PlatformTextInputEvent>();
    event->type = EVENT_TEXT_INPUT;
    event->window = application->window();
    event->text = std::move(value);
    game.postEvent(std::move(event));
    game.tick();
}

inline void save(EngineController &game) {
    game.pressGuiButton("MapBook_NoteSave");
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
}

inline void close(EngineController &game) {
    game.pressGuiButton("MapBook_Close");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void addAtCenter(EngineController &game, std::string_view value) {
    open(game);
    begin(game);
    text(game, std::string(value));
    save(game);
    close(game);
}
} // namespace map_note_test
