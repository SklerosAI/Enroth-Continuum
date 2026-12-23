#include <memory>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Timer.h"
#include "GUI/GUIWindow.h"
#include "Io/KeyboardActionMapping.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformEventHandler.h"

static void clickWindow(EngineController &game, Pointi point) {
    for (auto type : {EVENT_MOUSE_BUTTON_PRESS, EVENT_MOUSE_BUTTON_RELEASE}) {
        auto event = std::make_unique<PlatformMouseEvent>();
        event->type = type;
        event->window = application->window();
        event->button = BUTTON_LEFT;
        event->buttons = type == EVENT_MOUSE_BUTTON_PRESS ? BUTTON_LEFT : BUTTON_NONE;
        event->pos = point;
        game.postEvent(std::move(event));
    }
    game.tick();
}

GAME_TEST(MM8WindowInput, ResizedFullscreenAndRestoredWindowReachTheRecordTabs) {
    // The record's tabs stay clickable when the window mode changes and gameplay renders above 640x480.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &graphics = engine->config->graphics;
    const Sizei originalWindow = window->size();
    const Sizei originalRender(graphics.RenderWidth.value(), graphics.RenderHeight.value());
    const int originalFilter = graphics.RenderFilter.value();
    graphics.RenderWidth.setValue(800);
    graphics.RenderHeight.setValue(600);
    graphics.RenderFilter.setValue(2);
    auto modes = tapes.custom([] { return window->windowMode(); });
    auto presented = tapes.custom([] { return render->GetPresentDimensions(); });
    auto internal = tapes.custom([] { return render->GetRenderDimensions(); });
    auto tabs = tapes.custom([] { return current_character_screen_window; });
    auto screen = tapes.screen();
    game.resizeWindow(800, 600);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2); // The action opens the record from the next frame's message queue.
    EXPECT_EQ(screen.back(), SCREEN_CHARACTERS);
    clickWindow(game, {60, 440}); // Stats at (48, 352) on the record's 640x480 canvas.
    EXPECT_EQ(tabs.back(), WINDOW_CHARACTER_STATS);
    game.pressAndReleaseKey(PlatformKey::KEY_F11);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F11);
    game.tick();
    game.resizeWindow(1200, 720); // NullWindow has no desktop to supply the fullscreen size.
    game.tick();
    clickWindow(game, {20, 528});
    EXPECT_EQ(tabs.back(), WINDOW_CHARACTER_STATS);
    clickWindow(game, {327, 528}); // Skills at (138, 352) on the 640x480 canvas inside the 960x720 content area.
    EXPECT_EQ(tabs.back(), WINDOW_CHARACTER_SKILLS);
    game.pressAndReleaseKey(PlatformKey::KEY_F11);
    game.tick();
    clickWindow(game, {285, 440});
    EXPECT_EQ(tabs.back(), WINDOW_CHARACTER_INVENTORY);
    EXPECT_EQ(modes, tape(WINDOW_MODE_WINDOWED, WINDOW_MODE_BORDERLESS, WINDOW_MODE_FULLSCREEN_BORDERLESS, WINDOW_MODE_WINDOWED));
    EXPECT_EQ(presented, tape(Sizei(800, 600), Sizei(1200, 720), Sizei(800, 600)));
    EXPECT_EQ(internal, tape(Sizei(800, 600), Sizei(640, 480))); // The record draws on the native canvas.
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS));
    test.stopTaping();
    graphics.RenderWidth.setValue(originalRender.w);
    graphics.RenderHeight.setValue(originalRender.h);
    graphics.RenderFilter.setValue(originalFilter);
    game.resizeWindow(originalWindow.w, originalWindow.h);
    game.tick();
}

GAME_TEST(MM8WindowInput, ReturningFocusResumesPlayAndKeepsAnOpenBookPaused) {
    // Alt-tabbing during play resumes the world, and alt-tabbing with the quest book open keeps the world paused.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    using FocusState = std::tuple<bool, bool, bool>;
    FocusState duringLoss{};
    auto loss = tapes.custom([&] { return duringLoss; });
    auto paused = tapes.custom([] { return gameTimer->isPaused(); });
    auto screens = tapes.screen();
    const auto roundTrip = [&] {
        game.runGameRoutine([&] { // The engine does not draw another frame while inactive.
            PlatformWindowEvent event;
            event.window = application->window();
            event.type = EVENT_WINDOW_DEACTIVATE;
            application->eventHandler()->event(&event);
            duringLoss = {static_cast<bool>(engineFlags & ENGINE_APP_INACTIVE), gameTimer->isPaused(), animTimer->isPaused()};
            event.type = EVENT_WINDOW_ACTIVATE;
            application->eventHandler()->event(&event);
        });
        game.tick();
    };
    test.startTaping();
    game.tick();
    roundTrip();
    ASSERT_FALSE(paused.back());
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_QUESTS));
    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_BOOKS);
    roundTrip();
    EXPECT_EQ(loss, tape(FocusState(false, false, false), FocusState(true, true, true)));
    EXPECT_TRUE(paused.back());
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    EXPECT_EQ(paused, tape(false, true, false));
}
