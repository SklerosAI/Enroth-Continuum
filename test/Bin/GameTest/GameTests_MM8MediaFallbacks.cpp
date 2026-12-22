#include <cstdint>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Merging/MergingFileSystem.h"
#include "Library/Snapshots/CommonSnapshots.h"
#include "Library/Vid/VidSnapshots.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/GameMovieArchives.h"
#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

static Blob movieArchive(std::string_view name, const Blob &payload) {
    // VID layout: uint32_t entry count, a VidEntry_MM7 per entry, then the payloads.
    Blob result;
    BlobOutputStream stream(&result);
    serialize(uint32_t(1), &stream);
    VidEntry_MM7 entry = {};
    snapshot(std::string(name), &entry.name);
    entry.offset = sizeof(uint32_t) + sizeof(VidEntry_MM7);
    serialize(entry, &stream);
    stream.write(payload.str());
    stream.close();
    return result;
}

static void enterTempleWithSpace(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(9316, 9386, 1792), 0); // Mystic Medicine's doorstep.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void leaveHouseWithEscape(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Media, TruncatedMovieArchivesLeaveHousesUsable) {
    // Truncated movie archives stopped the game at startup instead of leaving houses without their room movies.
    createClassProfileHero(game);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    MemoryFileSystem overlay("truncated-movie-archives");
    for (std::string_view path : gameMovieArchivePaths(GameTitle::MM8))
        overlay.write(path, dfs->read(path).subBlob(0, 16)); // The count survives, the entry table doesn't.
    MergingFileSystem files({&overlay, dfs});
    ScopeGuard reopen([] { pMediaPlayer->Unload(); pMediaPlayer->Initialize(); });
    ScopedRollback<FileSystem *> data(&dfs, &files);
    pMediaPlayer->Initialize();

    auto screens = tapes.screen();
    auto paused = tapes.custom([] { return gameTimer->isPaused(); });
    auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
    ASSERT_NO_FATAL_FAILURE(leaveHouseWithEscape(game));
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME));
    EXPECT_EQ(paused, tape(false, true, false));
    EXPECT_EQ(movie, tape(false));
}

GAME_TEST(MM8Media, TruncatedMovieArchivesLetDefeatContinue) {
    // Truncated movie archives stopped the game at startup instead of letting party defeat go on without its movie.
    createDeathHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game)); // Keeps the opening greeting out of the fight.
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    MemoryFileSystem overlay("truncated-movie-archives");
    for (std::string_view path : gameMovieArchivePaths(GameTitle::MM8))
        overlay.write(path, dfs->read(path).subBlob(0, 16));
    MergingFileSystem files({&overlay, dfs});
    ScopeGuard reopen([] { pMediaPlayer->Unload(); pMediaPlayer->Initialize(); });
    ScopedRollback<FileSystem *> data(&dfs, &files);
    pMediaPlayer->Initialize();

    auto deaths = tapes.deaths();
    auto screens = tapes.screen();
    auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
    const Vec2f revived = pParty->pos.xy();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_EQ(deaths.frontBack(), tape(0, 1));
    EXPECT_MISSES(screens, SCREEN_VIDEO);
    EXPECT_EQ(screens.back(), SCREEN_GAME);
    EXPECT_EQ(movie, tape(false));
    EXPECT_NE(pParty->pos.xy(), revived);
}

GAME_TEST(MM8Media, MissingUndecodableOrTruncatedRoomMovieLeavesTheHouseUsable) {
    // A house whose room movie is missing, undecodable or cut short still opens, keeps time stopped and closes.
    createClassProfileHero(game);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game)); // This visit, with the shipped movies, names the room movie.
    const std::string room = houseAnimation(houseTable[window_SpeakInHouse->houseId()].uAnimationID).video_name;
    const Blob shipped = pMediaPlayer->houseMoviePayload(room);
    ASSERT_TRUE(shipped);
    ASSERT_NO_FATAL_FAILURE(leaveHouseWithEscape(game));
    ScopeGuard reopen([] { pMediaPlayer->Unload(); pMediaPlayer->Initialize(); });

    enum class Fault { Missing, Undecodable, Truncated };
    for (Fault fault : {Fault::Missing, Fault::Undecodable, Fault::Truncated}) {
        SCOPED_TRACE(static_cast<int>(fault));
        MemoryFileSystem overlay("room-movie");
        const auto paths = gameMovieArchivePaths(GameTitle::MM8);
        if (fault == Fault::Missing) {
            overlay.write(paths[0], movieArchive("absent.smk", Blob::fromString(std::string(256, '\0'))));
        } else if (fault == Fault::Undecodable) {
            overlay.write(paths[0], movieArchive(room + ".smk", Blob::fromString(std::string(256, 'x'))));
        } else {
            overlay.write(paths[0], movieArchive(room + ".smk", shipped.subBlob(0, shipped.size() / 2)));
        }
        overlay.write(paths[1], movieArchive("absent.smk", Blob::fromString(std::string(256, '\0'))));
        MergingFileSystem files({&overlay, dfs});
        ScopedRollback<FileSystem *> data(&dfs, &files);
        pMediaPlayer->Initialize();

        auto screens = tapes.screen();
        auto paused = tapes.custom([] { return gameTimer->isPaused(); });
        auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
        game.tick(); // The room movie loop runs once with the house open.
        ASSERT_NO_FATAL_FAILURE(leaveHouseWithEscape(game));
        test.stopTaping();
        EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME));
        EXPECT_EQ(paused, tape(false, true, false));
        if (fault != Fault::Truncated) // The first half of a cut clip can still decode and play.
            EXPECT_EQ(movie, tape(false));
    }
}

GAME_TEST(MM8Media, MissingOrUndecodableMapMusicLeavesTheMusicOff) {
    // Entering a map whose music track is missing or undecodable stops the music, and the game goes on.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId palace = pMapTable->GetMapInfo("d35.blv");
    const MusicId palaceTrack = pMapTable->pInfos[palace].musicId;
    const std::string trackPath = fmt::format("music/{}.mp3", std::to_underlying(palaceTrack));
    ASSERT_FALSE(dfs->exists(trackPath)); // Escaton's Palace names a track that MM8 doesn't ship.
    for (bool undecodable : {false, true}) {
        SCOPED_TRACE(undecodable);
        test.prepareForNextTest();
        createClassProfileHero(game);
        game.teleportTo(island, Vec3f(9316, 9386, 1792), 0);
        game.goToGame();
        ASSERT_EQ(pAudioPlayer->playingMusicTrack(), pMapTable->pInfos[island].musicId);
        MemoryFileSystem overlay("palace-music");
        if (undecodable)
            overlay.write(trackPath, Blob::fromString(std::string(4096, '\0')));
        MergingFileSystem files({&overlay, dfs});
        ScopedRollback<FileSystem *> data(&dfs, &files);

        auto maps = tapes.map();
        auto requests = tapes.music();
        auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
        auto screens = tapes.screen();
        test.startTaping();
        game.tick();
        game.teleportTo(palace, Vec3f(-704, -5312, 1), 90); // Where the Plane Between Planes door leaves the party.
        game.goToGame();
        test.stopTaping();
        EXPECT_EQ(maps, tape(island, palace));
        EXPECT_CONTAINS(requests.flatten(), palaceTrack);
        EXPECT_EQ(playing, tape(pMapTable->pInfos[island].musicId, MUSIC_INVALID));
        EXPECT_EQ(screens.back(), SCREEN_GAME);
    }
}
