#include <span>
#include <string>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

static auto endingScene() {
    // What the player is looking at, whether a movie is open, and whether time is stopped.
    return std::tuple(current_screen_type, pMovie_Track != nullptr, gameTimer->isPaused());
}

GAME_TEST(MM8Round52Media, EndingPlaysTheWinMovieBeforeTheCertificate) {
    // The MM8 ending went straight to the winner certificate without the win movie. The movie plays first, a key
    // skips it, and the certificate then takes input only after its own five seconds.
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const QuestBit ended = static_cast<QuestBit>(228); // The ending's script sets it once the certificate closes.
    enum class Exit { Escape, End };
    for (Exit exit : {Exit::Escape, Exit::End}) {
        SCOPED_TRACE(static_cast<int>(exit));
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        createClassProfileHero(game);
        engine->config->debug.NoVideo.setValue(false);
        // Ravenshore's arrival script plays the ending for a party with the first bit and without the second.
        pParty->_questBits.set(static_cast<QuestBit>(56));
        pParty->_questBits.reset(ended);

        auto videos = tapes.videoRequests();
        auto screens = tapes.screen();
        auto finished = tapes.questBit(ended);
        test.startTaping();
        game.tick();
        game.teleportTo(ravenshore, Vec3f(12894, -12153, 257), 270);
        ASSERT_EQ(endingScene(), std::tuple(SCREEN_VIDEO, true, true));
        if (exit == Exit::Escape) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        } else {
            for (int frame = 0; frame < 2000 && current_screen_type == SCREEN_VIDEO; ++frame)
                game.tick(); // Each tick shows the movie's next frame, at the movie's own pace.
        }
        ASSERT_EQ(endingScene(), std::tuple(SCREEN_GAMEOVER_WINDOW, false, true));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
        EXPECT_FALSE(pParty->_questBits[ended]);
        game.tick(51); // The certificate ignores input for its first five seconds.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        test.stopTaping();
        EXPECT_EQ(videos.flatten(), tape<std::string>("wingame"));
        EXPECT_CONTAINS(screens, SCREEN_VIDEO);
        EXPECT_EQ(screens.back(), SCREEN_GAMEOVER_WINDOW); // The farewell follows the rest of the ending's script.
        EXPECT_EQ(finished, tape(false, true));
    }
}

GAME_TEST(MM8Round52Media, DefeatShowsItsMovieAndTheRevivedPartyPlaysOn) {
    // Party defeat shows its movie, skipped or played to the end, and the revived party is back in the game with time
    // running.
    for (bool skip : {true, false}) {
        SCOPED_TRACE(skip);
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        createDeathHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game)); // Keeps the opening greeting out of the fight.
        engine->config->debug.NoVideo.setValue(false);
        const int deathsBefore = pParty->uNumDeaths;

        auto videos = tapes.videoRequests();
        auto screens = tapes.screen();
        auto deaths = tapes.deaths();
        test.startTaping();
        game.tick();
        spawnDeathKillers(game);
        for (int frame = 0; frame < 1800 && current_screen_type != SCREEN_VIDEO; ++frame)
            game.tick(); // The killers walk up and strike until the party falls.
        ASSERT_EQ(endingScene(), std::tuple(SCREEN_VIDEO, true, true));
        if (skip) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        for (int frame = 0; frame < 1800; ++frame) {
            if (pParty->uNumDeaths == deathsBefore + 1 && uGameState == GAME_STATE_PLAYING &&
                current_screen_type == SCREEN_GAME && !pGameLoadingUI_ProgressBar->IsActive())
                break;
            game.tick(); // The rest of the movie, then the respawn map's loading screen.
        }
        test.stopTaping();
        EXPECT_EQ(videos.flatten(), tape<std::string>("losegame"));
        EXPECT_CONTAINS(screens, SCREEN_VIDEO);
        EXPECT_EQ(deaths.frontBack(), tape(deathsBefore, deathsBefore + 1));
        EXPECT_EQ(endingScene(), std::tuple(SCREEN_GAME, false, false));
    }
}

GAME_TEST(MM8Round52Media, PromotionKeepsTheRoomMovieWithoutAFullscreenMovie) {
    // MM8 promotes inside the promoter's house with no movie of its own. The room movie stays open through the
    // promotion, and time stays stopped while the house is open.
    createNativePromotionHero(game);
    game.runGameRoutine([] {
        initializePromotionSubjects(std::span(promotionRosterOrder).first(1));
        givePromotionItem();
    });
    engine->config->debug.NoVideo.setValue(false);
    ASSERT_NO_FATAL_FAILURE(enterAuthoredPromotionHouse(game));

    auto videos = tapes.videoRequests();
    auto scene = tapes.custom([] { return endingScene(); });
    auto classes = tapes.custom([] { return pParty->pCharacters[0].classType; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pressPromotionChoice(game, initialPromotionTopic));
    test.stopTaping();
    EXPECT_TRUE(videos.flatten().empty());
    EXPECT_EQ(scene, tape(std::tuple(SCREEN_HOUSE, true, true)));
    EXPECT_EQ(classes, tape(CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION));
}
