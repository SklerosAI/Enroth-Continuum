#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include <glad/gl.h> // NOLINT: not a C system header.

#include "Testing/Game/GameTest.h"
#include "OffscreenCaptureForTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"

#include "Library/Image/ImageFunctions.h"
#include "Library/Platform/Application/PlatformApplication.h"

struct CreationWindowMode {
    const char *name;
    Sizei size;
    Recti canvas;
    int filter;
    Sizei renderSize = {640, 480};
};

// Expected native-canvas bounds in window coordinates, independent of the renderer's coordinate conversion.
static constexpr std::array<CreationWindowMode, 8> creationWindowModes = {{
    {"native", {640, 480}, {0, 0, 640, 480}, 2},
    {"double", {1280, 960}, {0, 0, 1280, 960}, 2},
    {"wide", {1280, 720}, {160, 0, 960, 720}, 2},
    {"tall", {800, 1000}, {0, 200, 800, 600}, 2},
    {"linear", {960, 720}, {0, 0, 960, 720}, 1},
    {"high-resolution", {1280, 960}, {0, 0, 1280, 960}, 2, {1280, 960}},
    {"wide-render", {1280, 720}, {160, 0, 960, 720}, 1, {1280, 720}},
    {"unfiltered", {1280, 720}, {160, 0, 960, 720}, 0}
}};

/** Reads the actual final backbuffer, rather than MakeFullScreenshot's internal render canvas. */
static RgbaImage presentedCreationFrame(EngineController &game, RgbaImage *native) {
    RgbaImage result;
    game.runGameRoutine([&] {
        render->BeginScene2D();
        render->ClearTarget(Color(0, 0, 0));
        pGUIWindow_CurrentMenu->Update();
        render->flushAndScale();
        *native = render->MakeFullScreenshot();
        const Sizei size = render->GetPresentDimensions();
        auto pixels = RgbaImage::uninitialized(size.w, size.h);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, size.w, size.h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.pixels().data());
        result = flipVertically(pixels);
        for (auto &pixel : result.pixels())
            pixel.a = 255;
        for (auto &pixel : native->pixels())
            pixel.a = 255;
    });
    return result;
}

static bool matchesCreationPixel(Color actual, RgbaImageView source, Pointi point, const CreationWindowMode &mode) {
    if (!mode.canvas.contains(point))
        return actual == Color(0, 0, 0);
    const float x = (point.x - mode.canvas.x + 0.5f) * 640 / mode.canvas.w;
    const float y = (point.y - mode.canvas.y + 0.5f) * 480 / mode.canvas.h;
    if (mode.filter != 1) {
        // At an exact source-pixel boundary, either equidistant nearest sample is valid. Use rational bounds.
        const int nx = (2 * (point.x - mode.canvas.x) + 1) * 640;
        const int ny = (2 * (point.y - mode.canvas.y) + 1) * 480;
        for (int sy = (ny - 1) / (2 * mode.canvas.h); sy <= ny / (2 * mode.canvas.h); ++sy)
            for (int sx = (nx - 1) / (2 * mode.canvas.w); sx <= nx / (2 * mode.canvas.w); ++sx)
                if (actual == source[std::min(sy, 479)][std::min(sx, 639)])
                    return true;
        return false;
    }
    const int left = std::floor(x - 0.5f);
    const int top = std::floor(y - 0.5f);
    const float dx = x - 0.5f - left;
    const float dy = y - 0.5f - top;
    const auto sample = [&](int sx, int sy) { return source[std::clamp(sy, 0, 479)][std::clamp(sx, 0, 639)]; };
    const Color a = sample(left, top);
    const Color b = sample(left + 1, top);
    const Color c = sample(left, top + 1);
    const Color d = sample(left + 1, top + 1);
    const auto channel = [&](auto member) {
        return std::lround((1 - dy) * ((1 - dx) * (a.*member) + dx * (b.*member)) +
                          dy * ((1 - dx) * (c.*member) + dx * (d.*member)));
    };
    const Color expected(channel(&Color::r), channel(&Color::g), channel(&Color::b));
    return std::abs(int(actual.r) - expected.r) <= 2 && std::abs(int(actual.g) - expected.g) <= 2 &&
           std::abs(int(actual.b) - expected.b) <= 2;
}

/** Posts ordinary mouse events at independently specified window pixels, without MapToPresent. */
static void clickCreationWindow(EngineController &game, Pointi point) {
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

GAME_TEST(MM8CreationScaling, DISABLED_PresentedWindowCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_CREATION_WINDOW_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_EQ(hero.classType, CLASS_MM8_KNIGHT);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    RgbaImage first;
    for (const auto &mode : creationWindowModes) {
        SCOPED_TRACE(mode.name);
        engine->config->graphics.RenderFilter.setValue(mode.filter);
        engine->config->graphics.RenderWidth.setValue(mode.renderSize.w);
        engine->config->graphics.RenderHeight.setValue(mode.renderSize.h);
        game.resizeWindow(mode.size.w, mode.size.h);
        game.tick(2);
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_EQ(window->size(), mode.size);
        ASSERT_EQ(render->GetPresentDimensions(), mode.size);
        game.moveMouse({630, 475});
        game.tick();
        RgbaImage native;
        const auto frame = presentedCreationFrame(game, &native);
        const auto path = fmt::format("{}-{}.png", stem, mode.name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), frame);
        ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
        if (!first)
            first = RgbaImage::copy(native);
        EXPECT_TRUE(std::ranges::equal(native.pixels(), first.pixels())); // Resizing must not move native controls, text or body parts within the canvas.
        ASSERT_EQ(frame.size(), mode.size);
        int mismatched = 0;
        for (int y = 0; y < frame.height(); ++y)
            for (int x = 0; x < frame.width(); ++x)
                if (!matchesCreationPixel(frame[y][x], native, {x, y}, mode))
                    ++mismatched;
        EXPECT_EQ(mismatched, 0);
        const auto click = [&](Pointi nativePoint) {
            clickCreationWindow(game, {mode.canvas.x + nativePoint.x * mode.canvas.w / 640,
                mode.canvas.y + nativePoint.y * mode.canvas.h / 480});
        };
        // The expanded stat cell's plus/minus centers and right-column skill label operate their own owners.
        const int might = hero._stats[ATTRIBUTE_MIGHT];
        click({175, 305}); // The old plus position now displays the signed bonus, without spending points.
        EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], might);
        click({192, 305});
        EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], might + 1);
        click({112, 305});
        EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], might);
        ASSERT_FALSE(hero.getSkillValue(SKILL_SPEAR));
        click({370, 245});
        EXPECT_TRUE(hero.getSkillValue(SKILL_SPEAR));
        click({275, 154});
        EXPECT_FALSE(hero.getSkillValue(SKILL_SPEAR));
        // Remove a wrapped label by clicking its second line.
        click({275, 357});
        EXPECT_TRUE(hero.getSkillValue(SKILL_BODYBUILDING));
        click({275, 163});
        EXPECT_FALSE(hero.getSkillValue(SKILL_BODYBUILDING));
        const int voice = hero.uVoiceID;
        click({176, 197});
        EXPECT_NE(hero.uVoiceID, voice);
        click({130, 225});
        EXPECT_EQ(hero.uVoiceID, voice);
        const auto expectIgnored = [&](Pointi point) {
            const auto stats = hero._stats;
            const auto face = hero.uCurrentFace;
            clickCreationWindow(game, point);
            EXPECT_EQ(hero._stats, stats);
            EXPECT_EQ(hero.uCurrentFace, face);
            EXPECT_EQ(hero.uVoiceID, voice);
            EXPECT_FALSE(hero.getSkillValue(SKILL_SPEAR));
            EXPECT_FALSE(hero.getSkillValue(SKILL_BODYBUILDING));
            EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        };
        if (mode.canvas.x) {
            expectIgnored({mode.canvas.x / 2, 305});
            expectIgnored({mode.size.w - mode.canvas.x / 2, 305});
        }
        if (mode.canvas.y) {
            expectIgnored({175, mode.canvas.y / 2});
            expectIgnored({175, mode.size.h - mode.canvas.y / 2});
        }
    }
    engine->config->graphics.RenderWidth.setValue(640);
    engine->config->graphics.RenderHeight.setValue(480);
    engine->config->graphics.RenderFilter.setValue(2);
    game.resizeWindow(640, 480);
    game.tick(2);
}


GAME_TEST(MM8CreationScaling, ConfiguredResolutionReturnsAfterCancelAndReentry) {
    for (const int filter : {2, 0}) {
        SCOPED_TRACE(filter);
        engine->config->graphics.RenderWidth.setValue(1280);
        engine->config->graphics.RenderHeight.setValue(960);
        engine->config->graphics.RenderFilter.setValue(filter);
        game.resizeWindow(1280, 720);
        game.tick(2);
        const Sizei configured = filter ? Sizei(1280, 960) : Sizei(1280, 720);
        ASSERT_EQ(render->GetRenderDimensions(), configured);
        for (int attempt = 0; attempt < 2; ++attempt) {
            game.pressGuiButton("MainMenu_NewGame");
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
            EXPECT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
            EXPECT_EQ(pGUIWindow_CurrentMenu->frameRect, Recti(0, 0, 640, 480));
            EXPECT_EQ(engine->config->graphics.RenderWidth.value(), 1280);
            EXPECT_EQ(engine->config->graphics.RenderHeight.value(), 960);
            EXPECT_EQ(engine->config->graphics.RenderFilter.value(), filter);
            auto &hero = pParty->pCharacters.rosterAt(0);
            const int might = hero._stats[ATTRIBUTE_MIGHT];
            clickCreationWindow(game, {448, 457}); // Expanded plus (192,305), in a 960x720 canvas with 160px side bars.
            EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], might + 1);
            game.pressGuiButton("PartyCreation_Cancel");
            game.tick(2);
            EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
            EXPECT_EQ(render->GetRenderDimensions(), configured);
        }
    }
    engine->config->graphics.RenderWidth.setValue(640);
    engine->config->graphics.RenderHeight.setValue(480);
    engine->config->graphics.RenderFilter.setValue(2);
    game.resizeWindow(640, 480);
    game.tick(2);
}

GAME_TEST(MM8CreationScaling, GameplayResolutionReturnsAfterCompletingCreation) {
    for (const int filter : {2, 0}) {
        SCOPED_TRACE(filter);
        engine->config->graphics.RenderWidth.setValue(1280);
        engine->config->graphics.RenderHeight.setValue(960);
        engine->config->graphics.RenderFilter.setValue(filter);
        game.resizeWindow(1280, 720);
        game.tick(2);
        createClassProfileHero(game);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(render->GetRenderDimensions(), filter ? Sizei(1280, 960) : Sizei(1280, 720));
        EXPECT_EQ(engine->config->graphics.RenderWidth.value(), 1280);
        EXPECT_EQ(engine->config->graphics.RenderHeight.value(), 960);
        EXPECT_EQ(engine->config->graphics.RenderFilter.value(), filter);
        game.goToMainMenu();
    }
    engine->config->graphics.RenderWidth.setValue(640);
    engine->config->graphics.RenderHeight.setValue(480);
    engine->config->graphics.RenderFilter.setValue(2);
    game.resizeWindow(640, 480);
    game.tick(2);
}
