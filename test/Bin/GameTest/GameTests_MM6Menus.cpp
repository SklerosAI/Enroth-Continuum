#include <cstdlib>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM6HudLayout.h"

#include "Library/Image/Png.h"
#include "Library/Logger/Logger.h"
#include "Library/Logger/LogSink.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/ScopeGuard.h"
#include "Utility/Streams/FileOutputStream.h"
#include "Utility/System/Path.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static bool isMainMenuButtonArt(const DrawnQuad &quad) {
    return quad.texture.starts_with("start") || quad.texture.starts_with("mm");
}

GAME_TEST(MM6Diagnostics, OptionalMediaAndHoverOnlyButtons) {
    // Owner-session warnings came from empty villager idle slots, silent house movies and clicks on HP/MP bars.
    // Expected silence must stay quiet, while a named missing sample must still report a real failure.
    startNewGameThroughInput(game);
    class WarningSink : public LogSink {
     public:
        virtual void write(const LogCategory &, LogLevel level, std::string_view message) override {
            if (level >= LOG_WARNING)
                warnings.emplace_back(message);
        }
        std::vector<std::string> warnings;
    } sink;
    LogSink *previous = detail::logger->sink();
    detail::logger->setSink(&sink);
    MM_AT_SCOPE_EXIT(detail::logger->setSink(previous));

    game.runGameRoutine([&] {
        for (int id : {1403, 1443, 1453}) {
            SoundInfo *sound = pSoundList->soundInfo(static_cast<SoundId>(id));
            ASSERT_NE(sound, nullptr);
            EXPECT_TRUE(sound->name.empty());
            EXPECT_FALSE(pAudioPlayer->loadSoundDataSource(sound));
        }
        auto movie = pMediaPlayer->loadFullScreenMovie("Bank"); // The shipped Smacker clip has no audio tracks.
        ASSERT_NE(movie, nullptr);
        EXPECT_GT(movie->GetWidth(), 0u);
        EXPECT_GT(movie->GetHeight(), 0u);
        movie->Play();
        EXPECT_TRUE(movie->IsPlaying());
        EXPECT_GE(movie->GetFrame().size(), static_cast<size_t>(movie->GetWidth()) * movie->GetHeight() * 4);
        movie->Stop();
    });
    const Recti &vitals = mm6HudVitalsHoverRects[1];
    game.pressAndReleaseButton(BUTTON_LEFT, vitals.x + 2, vitals.y + 2);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(sink.warnings.empty()) << (sink.warnings.empty() ? "" : sink.warnings.front());

    game.runGameRoutine([&] {
        SoundInfo missing;
        missing.name = "__missing_regression_sample__";
        EXPECT_FALSE(pAudioPlayer->loadSoundDataSource(&missing));
    });
    EXPECT_TRUE(std::ranges::any_of(sink.warnings, [](const std::string &message) {
        return message.find("__missing_regression_sample__ can't load sound header") != std::string::npos;
    }));
}

GAME_TEST(MM6MainMenu, ButtonArtAndMusic) {
    // The title screen played MM7's track, showed a still hover image with hit boxes as big as the art and drew the
    // hover image as the pressed one.
    auto quadsTape = tapes.hudQuads();
    auto musicTape = tapes.music();
    auto musicStartTape = tapes.musicStartSeconds();
    test.startTaping();

    game.pressAndReleaseButton(BUTTON_LEFT, 500, 90); // Load Game.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2); // The load screen closes on the first frame, the main menu opens on the second.
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);

    game.moveMouse(614, 30); // Under the right edge of the New Game art, outside its hit box.
    game.tick();
    game.moveMouse(500, 30);
    game.tick(10); // The hovered button animates to its last frame and turns back.
    game.pressAndReleaseButton(BUTTON_LEFT, 500, 30);
    game.tick();

    auto art = quadsTape.flatten().filter(isMainMenuButtonArt);
    EXPECT_EQ(musicTape.flatten(), tape(MusicId(13)));
    EXPECT_EQ(musicStartTape.flatten(), tape(18.5f));
    EXPECT_EQ(art, tape(DrawnQuad{"start00b", {482, 71}}, DrawnQuad{"mmloa1", {482, 71}}, DrawnQuad{"start00b", {482, 71}},
                        DrawnQuad{"start00a", {482, 9}}, DrawnQuad{"start01a", {482, 9}}, DrawnQuad{"start02a", {482, 9}},
                        DrawnQuad{"start03a", {482, 9}}, DrawnQuad{"start04a", {482, 9}}, DrawnQuad{"start05a", {482, 9}},
                        DrawnQuad{"start06a", {482, 9}}, DrawnQuad{"start05a", {482, 9}}, DrawnQuad{"mmnew1", {482, 9}}));
}

GAME_TEST(MM6MainMenu, CreditsPreserveProjectAttribution) {
    auto musicTape = tapes.music();
    auto videoTape = tapes.videoRequests();
    auto screenTape = tapes.screen();
    auto textTape = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    game.pressGuiButton("MainMenu_Credits");
    game.tick(4);
    EXPECT_EQ(current_screen_type, SCREEN_CREATORS);
    EXPECT_EQ(videoTape.flatten(), tape("credits"));
    EXPECT_MISSES(musicTape.flatten(), MUSIC_CREDITS);
    EXPECT_CONTAINS(textTape.flatten(), "Enroth Continuum\n\nBuilt on OpenEnroth\n\nEngine by the OpenEnroth\nteam and contributors.\n\n"
                    "Fork changes by SklerosAI.\n\nLGPL-3.0-or-later\n\nOriginal game credits\nappear in the movie.");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CREATORS, SCREEN_GAME));
}

GAME_TEST(MM6MainMenu, CreditsMovieCanBeSkippedToProjectAttribution) {
    // MM6 Credits should play the original movie when the scrolling option is on.
    auto &scroll = engine->config->gameplay.FixCreditsScrollRate;
    const bool previous = scroll.value();
    MM_AT_SCOPE_EXIT(scroll.setValue(previous));
    scroll.setValue(true);
    auto screenTape = tapes.screen();
    auto videoTape = tapes.videoRequests();
    test.startTaping();
    engine->config->debug.NoVideo.setValue(false);
    game.tick();
    game.pressGuiButton("MainMenu_Credits");
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_VIDEO);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_CREATORS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_EQ(videoTape.flatten(), tape("credits"));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_VIDEO, SCREEN_CREATORS, SCREEN_GAME));
}

GAME_TEST(MM6MonsterPopup, NativeOffsetsAndAttackAnimation) {
    auto quadsTape = tapes.hudQuads();
    for (int monster : {115, 40}) {
        game.goToMainMenu();
        startNewGameThroughInput(game);
        const Vec3f position = pParty->pos;
        const int actor = game.spawnMonster(position + Vec3f(300, 0, 0), static_cast<MonsterId>(monster), SPAWN_DUMMY)->id;
        game.teleportTo(engine->_currentLoadedMapId, position, 0);
        game.tick(2);
        game.pointMouseAtActor(actor);
        const std::string bored = pSpriteFrameTable->GetFrame(pActors[actor].spriteIds[ANIM_Bored], 0_ticks)->sprites[0]->name();
        const std::string attack = pSpriteFrameTable->GetFrame(pActors[actor].spriteIds[ANIM_AtkMelee], 0_ticks)->sprites[0]->name();
        test.startTaping();
        game.pressButton(BUTTON_RIGHT);
        game.tick(2400);
        game.releaseButton(BUTTON_RIGHT);
        game.tick();
        test.stopTaping();
        const auto boredFrames = quadsTape.flatten().filter([&](const DrawnQuad &quad) { return quad.texture == bored; });
        const auto attackFrames = quadsTape.flatten().filter([&](const DrawnQuad &quad) { return quad.texture == attack; });
        ASSERT_FALSE(boredFrames.empty());
        EXPECT_EQ(boredFrames[0].position.y, monster == 115 ? 22 : -48);
        EXPECT_FALSE(attackFrames.empty());
        bool sawAttack = false, boredAfterAttack = false;
        for (const DrawnQuad &quad : quadsTape.flatten()) {
            if (quad.texture == attack)
                sawAttack = true;
            if (quad.texture == bored && sawAttack)
                boredAfterAttack = true;
        }
        EXPECT_TRUE(boredAfterAttack);
    }
}

GAME_TEST(MM6GameMenu, ButtonsMatchArt) {
    // The escape menu had MM7's button layout over MM6's art, so Resume Game started a new game and Load Game quit.
    startNewGameThroughInput(game);
    auto screenTape = tapes.screen();
    test.startTaping();

    const Pointi resume(128, 180), controls(350, 180), load(350, 233), save(128, 286);
    for (Pointi button : {resume, controls, load, save}) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2); // The game stops on the first frame, the menu opens on the second.
        game.pressAndReleaseButton(BUTTON_LEFT, button);
        game.tick(2); // The menu takes the click on the second frame.
        if (button != resume) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
    }

    EXPECT_EQ(screenTape, tape(SCREEN_MENU, SCREEN_GAME, SCREEN_MENU, SCREEN_OPTIONS, SCREEN_GAME, SCREEN_MENU, SCREEN_LOADGAME, SCREEN_GAME,
                               SCREEN_MENU, SCREEN_SAVEGAME, SCREEN_GAME));
}

GAME_TEST(MM6GameMenu, PressedButtonArt) {
    // The Escape menu buttons showed no pressed art before their action.
    auto quadsTape = tapes.hudQuads();
    auto screenTape = tapes.screen();
    for (int input : {0, 1, 2}) {
        SCOPED_TRACE(input);
        startNewGameThroughInput(game);
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2); // The game stops on the first frame, the menu opens on the second.
        if (input == 0) {
            game.pressAndReleaseButton(BUTTON_LEFT, 350, 180); // Controls.
        } else if (input == 1) {
            game.pressAndReleaseKey(PlatformKey::KEY_C);
        } else {
            game.moveMouse(639, 479);
            for (int button = 0; button < 4; button++) {
                game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        }
        game.tick(2); // The menu presents the pressed button, then acts on the input.
        test.stopTaping();
        game.goToMainMenu();
    }

    auto pressed = quadsTape.flatten().filter([](const DrawnQuad &quad) { return quad.texture == "control1"; });
    EXPECT_EQ(pressed, tape(DrawnQuad{"control1", {242, 160}}, DrawnQuad{"control1", {242, 160}}, DrawnQuad{"control1", {242, 160}}));
    EXPECT_EQ(screenTape, tape(SCREEN_MENU, SCREEN_OPTIONS, SCREEN_MENU, SCREEN_OPTIONS, SCREEN_MENU, SCREEN_OPTIONS));
}

GAME_TEST(MM6GameMenu, Controls) {
    // The Controls screen had MM7's options layout and its key binding and video buttons, which MM6 doesn't have.
    startNewGameThroughInput(game);
    auto screenTape = tapes.screen();
    auto quadsTape = tapes.hudQuads();
    auto soundTape = tapes.config(engine->config->settings.SoundLevel);
    auto musicTape = tapes.config(engine->config->settings.MusicLevel);
    auto turnTape = tapes.config(engine->config->settings.TurnSpeed);
    auto walkTape = tapes.config(engine->config->settings.WalkSound);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2); // The game stops on the first frame, the menu opens on the second.
    game.pressAndReleaseButton(BUTTON_LEFT, 350, 180); // Controls.
    game.tick(2); // The menu takes the click on the second frame.
    game.pressAndReleaseButton(BUTTON_LEFT, 446, 169); // Sound volume right arrow.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 278 + 16 * 3 + 8, 220); // Fourth notch of the music volume.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 57, 270); // 16x turn rate.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 133, 301); // Walksound.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 358, 310); // Resume Game.
    game.tick(2);

    auto art = quadsTape.flatten();
    EXPECT_EQ(screenTape, tape(SCREEN_MENU, SCREEN_OPTIONS, SCREEN_GAME));
    EXPECT_EQ(soundTape, tape(1, 2));
    EXPECT_EQ(musicTape, tape(1, 3));
    EXPECT_EQ(turnTape, tape(0, 128));
    EXPECT_EQ(walkTape, tape(true, false));
    EXPECT_CONTAINS(art, (DrawnQuad{"controlbg", {8, 132}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"con_high", {171, 212}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"con_smoo", {171, 262}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"con_16x", {21, 262}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"con_x", {21, 293}})); // Walksound, before the click.
    EXPECT_CONTAINS(art, (DrawnQuad{"con_x", {21, 312}})); // Show Damage.
    EXPECT_CONTAINS(art, (DrawnQuad{"convol20", {294, 161}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"con_arrr", {438, 161}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"convol30", {310, 161}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"convol40", {326, 212}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"convol20", {294, 262}}));
    EXPECT_MISSES(art, (DrawnQuad{"con_16x", {22, 270}}));
}

GAME_TEST(MM6GameMenu, VoiceVolumeSample) {
    // Turning the voice volume up played MM7's sample 5788, MM6 plays its first male voice's line 22.
    startNewGameThroughInput(game);
    auto soundsTape = tapes.sounds();
    auto voiceTape = tapes.config(engine->config->settings.VoiceLevel);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2); // The game stops on the first frame, the menu opens on the second.
    game.pressAndReleaseButton(BUTTON_LEFT, 350, 180); // Controls.
    game.tick(2); // The menu takes the click on the second frame.
    game.pressAndReleaseButton(BUTTON_LEFT, 446, 270); // Voice volume right arrow.
    game.tick(2); // The menu takes the click on the second frame.

    EXPECT_EQ(voiceTape, tape(1, 2));
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(5044));
    EXPECT_MISSES(soundsTape.flatten(), SOUND_hf445a);
}

GAME_TEST(MM6GameMenu, SaveAndLoadScreens) {
    // The Save and Load screens drew MM7's button art, which MM6 doesn't have, over MM6's art, and their buttons sat
    // where MM7 puts them.
    startNewGameThroughInput(game);
    auto screenTape = tapes.screen();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2); // The game stops on the first frame, the menu opens on the second.
    game.pressAndReleaseButton(BUTTON_LEFT, 128, 286); // Save Game.
    game.tick(2); // The menu takes the click on the second frame.
    game.pressAndReleaseButton(BUTTON_LEFT, 224, 330); // The down arrow.
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 406, 320); // The cross.
    game.tick(2); // The cross shows pressed on the first frame and closes the screen on the second.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 350, 233); // Load Game.
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 224, 201); // The up arrow.
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 306, 320); // The check mark, with no save to load.
    game.tick(2);

    auto art = quadsTape.flatten().filter([](const DrawnQuad &quad) {
        return quad.texture == "loadsave" || quad.texture.ends_with("_up") || quad.texture.starts_with("ls_") || quad.texture.starts_with("x_") ||
               quad.texture.starts_with("sarr") || quad.texture == "check_p" || quad.texture == "con_x";
    });
    EXPECT_EQ(screenTape, tape(SCREEN_MENU, SCREEN_SAVEGAME, SCREEN_GAME, SCREEN_MENU, SCREEN_LOADGAME));
    const DrawnQuad panel{"loadsave", {8, 8}}, saveHeader{"save_up", {18, 141}}, loadHeader{"load_up", {18, 141}};
    EXPECT_EQ(art, tape(panel, saveHeader, panel, saveHeader, panel, saveHeader, DrawnQuad{"sarr2_pr", {216, 323}}, panel, saveHeader, panel,
                        saveHeader, DrawnQuad{"x_d", {376, 306}}, panel, loadHeader, panel, loadHeader, panel, loadHeader,
                        DrawnQuad{"sarr1_pr", {216, 194}}, panel, loadHeader, panel, loadHeader, DrawnQuad{"check_p", {276, 306}}));
}

GAME_TEST(MM6OffscreenFrame, DISABLED_MenusCapture) {
    // Hidden captures of the title screen with New Game hovered, the escape menu, Controls, Save and Load. Each one goes
    // next to MM6_OFFSCREEN_CAPTURE_PATH with a suffix.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePath = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    const std::string_view destination(capturePath);
    ASSERT_TRUE(destination.starts_with("/tmp/") || destination.starts_with("/private/tmp/"));
    ASSERT_TRUE(destination.ends_with(".png"));

    auto capture = [&](std::string_view suffix, bool world) {
        RgbaImage frame;
        game.runGameRoutine([&frame, world] {
            render->ClearTarget(Color(0, 0, 0));
            if (world) {
                engine->drawWorld();
                engine->drawHUD();
            }
            GUI_UpdateWindows();
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
        });
        FileOutputStream output{Path(fmt::format("{}-{}.png", destination.substr(0, destination.size() - 4), suffix))};
        output.write(png::encode(frame));
        output.close();
    };

    game.moveMouse(500, 30);
    game.tick(8);
    capture("title", false);
    startNewGameThroughInput(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    capture("escape", true);
    game.pressAndReleaseButton(BUTTON_LEFT, 350, 180); // Controls.
    game.tick(2);
    capture("controls", true);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 128, 286); // Save Game.
    game.tick(2);
    capture("save", true);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, 350, 233); // Load Game.
    game.tick(2);
    capture("load", true);
}
