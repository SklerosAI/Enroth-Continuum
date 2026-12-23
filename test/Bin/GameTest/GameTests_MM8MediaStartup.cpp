#include "MM8MediaStartupCapture.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Application/Startup/GameStarter.h"

#include "Engine/Components/Control/EngineControlComponent.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Timer.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Proxy/ProxyOpenGLContext.h"

#include "Media/Audio/AudioPlayer.h"

#include "Testing/Game/CommonTapeRecorder.h"
#include "Testing/Game/TestController.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "OffscreenCaptureForTest.h"

struct IntroCaptureSession {
    EngineController &game;
    TestController &test;
};

static IntroCaptureSession *introCaptureSession = nullptr;

class IntroFrameReader final : public ProxyOpenGLContext {
 public:
    virtual void swapBuffers() override {
        if (frame.pixels().empty() && current_screen_type == SCREEN_VIDEO) {
            RgbaImage candidate = render->MakeFullScreenshot();
            const bool hasImage = std::ranges::any_of(candidate.pixels(), [](Color pixel) { return pixel.r > 16 || pixel.g > 16 || pixel.b > 16; });
            if (hasImage) {
                for (Color &pixel : candidate.pixels())
                    pixel.a = 255;
                frame = std::move(candidate);
            }
        }
        ProxyOpenGLContext::swapBuffers();
    }

    RgbaImage frame;
};

TEST(MM8MediaStartup, DISABLED_CaptureIntroAndSkipToMainMenu) {
    // Normal startup plays the three logos and the intro. Escape from the intro returns to the title.
    ASSERT_NE(introCaptureSession, nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));

    auto &[game, test] = *introCaptureSession;
    CommonTapeRecorder tapes(&test);
    auto requests = tapes.videoRequests();
    auto screens = tapes.screen();
    auto paused = tapes.custom([] { return gameTimer->isPaused(); });
    auto music = tapes.music();
    const std::array<std::string_view, 4> sequence = {"3dologo", "new world logo", "jvc", "Intro"};
    test.startTaping();
    game.tick();
    for (size_t index = 0; index < sequence.size(); ++index) {
        SCOPED_TRACE(sequence[index]);
        ASSERT_EQ(requests.flatten().size(), index + 1);
        ASSERT_EQ(requests.flatten().back(), sequence[index]);
        ASSERT_EQ(screens.back(), SCREEN_VIDEO);
        ASSERT_TRUE(paused.back());
        if (index + 1 < sequence.size()) {
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
        }
    }

    IntroFrameReader *reader = nullptr;
    RgbaImage frame;
    game.runGameRoutine([&] { reader = application->installComponent(std::make_unique<IntroFrameReader>()); });
    {
        ScopeGuard removeReader([&] { application->removeComponent<IntroFrameReader>(); });
        for (int tick = 0; tick < 120 && reader->frame.pixels().empty() && screens.back() == SCREEN_VIDEO; ++tick)
            game.tick(); // The intro opens on black before its opening imagery appears.
        ASSERT_FALSE(reader->frame.pixels().empty());
        frame = std::move(reader->frame);
    }

    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_VIDEO);
    ASSERT_TRUE(music.flatten().empty());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.tick(); // The startup loading state draws once before completing initialization.
    test.stopTaping();
    ASSERT_EQ(requests.flatten(), tape<std::string>("3dologo", "new world logo", "jvc", "Intro"));
    ASSERT_EQ(screens, tape(SCREEN_VIDEO, SCREEN_GAME));
    ASSERT_EQ(music.flatten(), tape(MusicId(14)));
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    writeOffscreenCapture(path, frame);
}

int runMM8IntroCapture(GameStarter &starter, FileSystem *testFiles) {
    PlatformApplication *app = starter.application();
    int result = 1;
    app->component<EngineControlComponent>()->runControlRoutine([&](EngineController *game) {
        TestController test(game, testFiles, 1000.0f);
        IntroCaptureSession session{*game, test};
        introCaptureSession = &session;
        MM_AT_SCOPE_EXIT(introCaptureSession = nullptr);
        result = RUN_ALL_TESTS();
        if (result != 0)
            throw Exception("MM8 intro capture failed.");
        game->pressGuiButton("MainMenu_ExitGame");
    });
    // Let the control routine arm its tapes before Game::run enters the startup FSM.
    app->openGLContext()->swapBuffers();
    starter.run();
    return result;
}
