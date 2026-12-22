#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Library/Vid/VidReader.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/GameMovieArchives.h"
#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"

static auto endingScene() {
    // What the player is looking at, whether a movie is open, and whether time is stopped.
    return std::tuple(current_screen_type, pMovie_Track != nullptr, gameTimer->isPaused());
}

static std::vector<EvtProgram> nativeEventPrograms() {
    // global.evt and the evt file of every map in mapstats.txt.
    std::vector<EvtProgram> result;
    result.push_back(EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8));
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm") && !file.ends_with(".blv"))
            continue;
        const std::string evt = file.substr(0, file.size() - 4) + ".evt";
        result.push_back(EvtProgram::load(engine->resources()->eventsData(evt), GameTitle::MM8));
    }
    return result;
}

static bool soundResolves(SoundId id) {
    SoundInfo *info = pSoundList->soundInfo(id);
    return info && !pAudioPlayer->LoadSound(info->name).empty();
}

GAME_TEST(MM8Round52Media, MediaLedgerMatchesTheRuntime) {
    // Every movie, track and sound that MM8's engine calls and data tables name resolves to a shipped file, except the
    // shipped gaps the private media ledger lists. The counts are the ledger's.
    const auto archives = gameMovieArchivePaths(GameTitle::MM8);
    EXPECT_EQ(VidReader(dfs->read(archives[0])).ls().size(), 91);
    EXPECT_EQ(VidReader(dfs->read(archives[1])).ls().size(), 51);
    for (std::string_view movie : {"3dologo", "new world logo", "jvc", "Intro", "losegame", "wingame"})
        EXPECT_TRUE(pMediaPlayer->hasHouseMoviePayload(movie)) << movie;

    std::vector<EvtProgram> programs = nativeEventPrograms();
    EXPECT_EQ(programs.size(), 62);
    std::vector<std::string> scriptMovies;
    int soundSteps = 0;
    std::set<SoundId> scriptSounds;
    for (EvtProgram &program : programs) {
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_ShowMovie))
            scriptMovies.push_back(trimRemoveQuotes(program.instruction(trigger.eventId, trigger.eventStep).str));
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_PlaySound)) {
            ++soundSteps;
            scriptSounds.insert(program.instruction(trigger.eventId, trigger.eventStep).data.sound_descr.sound_id);
        }
    }
    EXPECT_EQ(scriptMovies.size(), 8);
    for (const std::string &movie : scriptMovies)
        EXPECT_TRUE(pMediaPlayer->hasHouseMoviePayload(movie)) << movie;
    EXPECT_EQ(soundSteps, 63);
    EXPECT_EQ(scriptSounds.size(), 22);
    for (SoundId sound : scriptSounds)
        EXPECT_TRUE(soundResolves(sound)) << std::to_underlying(sound);

    int maps = 0;
    std::set<std::string> mapsWithoutTrack;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &info = pMapTable->pInfos[map];
        if (!info.fileName.ends_with(".odm") && !info.fileName.ends_with(".blv"))
            continue;
        ++maps;
        if (!dfs->exists(fmt::format("music/{}.mp3", std::to_underlying(info.musicId))))
            mapsWithoutTrack.insert(ascii::toLower(info.fileName));
    }
    EXPECT_EQ(maps, 61);
    EXPECT_EQ(mapsWithoutTrack, std::set<std::string>{"d35.blv"}); // Escaton's Palace names track 1, which MM8 doesn't ship.
    int tracks = 0;
    for (int track = 0; track < 32; ++track)
        tracks += dfs->exists(fmt::format("music/{}.mp3", track));
    EXPECT_EQ(tracks, 14);
    EXPECT_TRUE(dfs->exists("music/14.mp3")); // The title screen.
    EXPECT_TRUE(dfs->exists("music/15.mp3")); // The credits.

    int houses = 0;
    std::set<int> housesWithoutMovie, housesWithoutGreeting;
    for (HouseId house : houseTable.indices()) {
        if (houseTable[house].name.empty())
            continue;
        ++houses;
        const HouseAnimDescr room = houseAnimation(houseTable[house].uAnimationID);
        if (!pMediaPlayer->hasHouseMoviePayload(room.video_name))
            housesWithoutMovie.insert(std::to_underlying(house));
        if (room.uRoomSoundId && !pSoundList->soundInfo(SoundId(30000 + 100 * room.uRoomSoundId + 1)))
            housesWithoutGreeting.insert(std::to_underlying(house));
    }
    EXPECT_EQ(houses, 525);
    EXPECT_EQ(housesWithoutMovie, std::set<int>({215, 499})); // 499 is the drained lair's still picture, no event opens 215.
    EXPECT_EQ(housesWithoutGreeting, std::set<int>{47}); // Its sound set has no records in dsounds.bin.

    std::set<int> monsterSounds, monsterSoundsWithoutRecord;
    for (const MonsterDesc &monster : pMonsterList->monsters) {
        for (SoundId sound : monster.soundSampleIds) {
            if (sound == SOUND_Invalid)
                continue;
            monsterSounds.insert(std::to_underlying(sound));
            if (!pSoundList->soundInfo(sound))
                monsterSoundsWithoutRecord.insert(std::to_underlying(sound));
            else
                EXPECT_TRUE(soundResolves(sound)) << std::to_underlying(sound);
        }
    }
    EXPECT_EQ(monsterSounds.size(), 259);
    EXPECT_EQ(monsterSoundsWithoutRecord, std::set<int>({1033, 1043, 1053, 1063, 1073, 1083, 1113, 1143, 1550, 1553, 1564,
                                                         1565, 1583, 1590, 1591, 1592, 1593, 1603, 1613, 1623}));

    std::set<int> decorationSounds;
    for (const DecorationData &decoration : pDecorationTable->decorations) {
        if (decoration.uSoundID == SOUND_Invalid)
            continue;
        decorationSounds.insert(std::to_underlying(decoration.uSoundID));
        EXPECT_TRUE(soundResolves(decoration.uSoundID)) << std::to_underlying(decoration.uSoundID);
    }
    EXPECT_EQ(decorationSounds, std::set<int>({300, 308, 310, 465}));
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
