#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameStates/GameFsmBuilder.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIRest.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Merging/MergingFileSystem.h"
#include "Library/Fsm/Fsm.h"
#include "Library/Platform/Interface/PlatformEvents.h"
#include "Library/Snapshots/CommonSnapshots.h"
#include "Library/Vid/VidSnapshots.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/GameMovieArchives.h"
#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

static Blob movieArchive(std::initializer_list<std::string_view> names, const Blob &payload) {
    // VID layout: uint32_t entry count, a VidEntry_MM7 per entry, then the payloads. Every entry gets the same payload.
    Blob result;
    BlobOutputStream stream(&result);
    serialize(static_cast<uint32_t>(names.size()), &stream);
    size_t offset = sizeof(uint32_t) + names.size() * sizeof(VidEntry_MM7);
    for (std::string_view name : names) {
        VidEntry_MM7 entry = {};
        snapshot(std::string(name), &entry.name);
        entry.offset = static_cast<uint32_t>(offset);
        serialize(entry, &stream);
        offset += payload.size();
    }
    for (size_t i = 0; i < names.size(); i++)
        stream.write(payload.str());
    stream.close();
    return result;
}

enum class MovieDamage { Missing, Undecodable, ArchiveCutInHalf };

static void damageMovies(MemoryFileSystem *overlay, MovieDamage damage, std::initializer_list<std::string_view> movies) {
    // Writes both MM8 movie archives into the overlay, with the named movies left out, filled with bytes no decoder
    // accepts, or with each archive cut in half.
    const auto paths = gameMovieArchivePaths(GameTitle::MM8);
    if (damage == MovieDamage::ArchiveCutInHalf) {
        for (std::string_view path : paths) {
            const Blob archive = dfs->read(path);
            overlay->write(path, archive.subBlob(0, archive.size() / 2)); // Both shipped archives have entries past the cut, so neither opens.
        }
        return;
    }
    const Blob filler = Blob::fromString(std::string(256, '\0'));
    overlay->write(paths[0], movieArchive({"absent.smk"}, filler));
    if (damage == MovieDamage::Missing) {
        overlay->write(paths[1], movieArchive({"absent.bik"}, filler));
    } else {
        overlay->write(paths[1], movieArchive(movies, Blob::fromString(std::string(256, 'x'))));
    }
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

static auto movieScene() {
    // What the player is looking at, whether a movie is open, and whether time and music are stopped.
    return std::tuple(current_screen_type, pMovie_Track != nullptr, gameTimer->isPaused(), pAudioPlayer->isMusicPaused());
}

enum class MovieExit { Escape, Space, Click, End };

static void leaveMovie(EngineController &game, MovieExit exit) {
    // Skips the fullscreen movie with a key or a click, or lets it play to its last frame.
    if (exit == MovieExit::End) {
        for (int frame = 0; frame < 1000 && current_screen_type == SCREEN_VIDEO; ++frame)
            game.tick(); // Each tick shows the movie's next frame, at the movie's own pace.
        return;
    }
    if (exit == MovieExit::Click) {
        game.pressAndReleaseButton(BUTTON_LEFT);
    } else {
        game.pressAndReleaseKey(exit == MovieExit::Escape ? PlatformKey::KEY_ESCAPE : PlatformKey::KEY_SPACE);
    }
    game.tick();
}

static void enterIndoorHouseWithSpace(EngineController &game, HouseId house) {
    // Faces a door of the house from the floor in front of it and presses Space, or clicks the door if Space doesn't
    // reach it.
    const auto opensHouse = [house](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
    };
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (!face.Clickable() || !engine->_localEventMap.isInteractive(face.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(face.eventId), opensHouse))
            continue;
        if (face.facePlane.normal.xy().length() < 0.5f || !aimAtIndoorFace(game, faceId))
            continue;
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type != SCREEN_HOUSE) {
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2); // The event runs on the frame after the click.
        }
        if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house)
            return;
        game.goToGame();
    }
    FAIL() << "No door of house " << std::to_underlying(house) << " opened";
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
            overlay.write(paths[0], movieArchive({"absent.smk"}, Blob::fromString(std::string(256, '\0'))));
        } else if (fault == Fault::Undecodable) {
            overlay.write(paths[0], movieArchive({room + ".smk"}, Blob::fromString(std::string(256, 'x'))));
        } else {
            overlay.write(paths[0], movieArchive({room + ".smk"}, shipped.subBlob(0, shipped.size() / 2)));
        }
        overlay.write(paths[1], movieArchive({"absent.smk"}, Blob::fromString(std::string(256, '\0'))));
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

GAME_TEST(MM8Media, MissingUndecodableOrCutStartupMoviesFallThroughToLoading) {
    // With the logo and intro movies missing, undecodable or in archives cut in half, startup passes every movie
    // state without showing a movie and goes on to the step that loads the main menu.
    ScopeGuard reopen([] { pMediaPlayer->Unload(); pMediaPlayer->Initialize(); });
    for (MovieDamage damage : {MovieDamage::Missing, MovieDamage::Undecodable, MovieDamage::ArchiveCutInHalf}) {
        SCOPED_TRACE(static_cast<int>(damage));
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        engine->config->debug.NoVideo.setValue(false);
        engine->config->debug.NoLogo.setValue(false);
        engine->config->debug.NoIntro.setValue(false);
        MemoryFileSystem overlay("startup-movies");
        damageMovies(&overlay, damage, {"3dologo.smk", "new world logo.bik", "jvc.bik", "intro.bik"});
        MergingFileSystem files({&overlay, dfs});
        ScopedRollback<FileSystem *> data(&dfs, &files);
        pMediaPlayer->Initialize();
        for (std::string_view movie : {"3dologo", "new world logo", "jvc", "Intro"})
            ASSERT_EQ(pMediaPlayer->hasHouseMoviePayload(movie), damage == MovieDamage::Undecodable);

        auto videos = tapes.videoRequests();
        auto screens = tapes.screen();
        auto menus = tapes.custom([] { return GetCurrentMenuID(); });
        test.startTaping();
        game.tick();
        std::unique_ptr<Fsm> startup = GameFsmBuilder::buildFsm("Start"); // Runs the chain until a state has to wait.
        game.tick();
        test.stopTaping();
        EXPECT_EQ(videos.flatten(), tape<std::string>("3dologo", "new world logo", "jvc", "Intro"));
        EXPECT_EQ(screens, tape(SCREEN_GAME));
        EXPECT_EQ(menus, tape(MENU_MAIN));
    }
}

GAME_TEST(MM8Media, MissingUndecodableOrCutScriptMovieLetsTheLairLeverFinish) {
    // Pulling the Balthazar Lair lever, whose script shows a movie halfway through, still ends the minotaur rescue
    // quest and marks the lever pulled when the movie is missing, undecodable or in archives cut in half, and the
    // party stays in the game with time running.
    const QuestBit rescue = static_cast<QuestBit>(30); // Rescue the minotaurs trapped in their lair.
    ScopeGuard reopen([] { pMediaPlayer->Unload(); pMediaPlayer->Initialize(); });
    for (MovieDamage damage : {MovieDamage::Missing, MovieDamage::Undecodable, MovieDamage::ArchiveCutInHalf}) {
        SCOPED_TRACE(static_cast<int>(damage));
        test.prepareForNextTest();
        createClassProfileHero(game);
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.NoVideo.setValue(false);
        pParty->_questBits.set(rescue); // The quest comes from Ravage Roaming, outside the lair.
        game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(1, -100, -85), 271); // Where the out08 door leaves the party.
        game.goToGame();
        const MapId lair = engine->_currentLoadedMapId;
        MemoryFileSystem overlay("script-movie");
        damageMovies(&overlay, damage, {"savemino.bik"});
        MergingFileSystem files({&overlay, dfs});
        ScopedRollback<FileSystem *> data(&dfs, &files);
        pMediaPlayer->Initialize();
        ASSERT_EQ(pMediaPlayer->hasHouseMoviePayload("savemino"), damage == MovieDamage::Undecodable);

        auto screens = tapes.screen();
        auto paused = tapes.custom([] { return gameTimer->isPaused(); });
        auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
        auto quest = tapes.questBit(rescue);
        auto pulled = tapes.custom([=] { return mapVariable(lair, 9); });
        test.startTaping();
        game.tick();
        clickEvent(game, 22); // The quest bit goes before the movie, the lever's map variable after it.
        test.stopTaping();
        EXPECT_EQ(screens, tape(SCREEN_GAME));
        EXPECT_EQ(paused, tape(false));
        EXPECT_EQ(movie, tape(false));
        EXPECT_EQ(quest, tape(true, false));
        EXPECT_EQ(pulled, tape<std::optional<int>>(0, 1));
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

GAME_TEST(MM8Media, TruncatedMapMusicPlaysWhatIsLeft) {
    // Entering a map whose music track is cut short inside a frame plays what is left of the track, and the game
    // goes on.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId palace = pMapTable->GetMapInfo("d35.blv");
    const MusicId islandTrack = pMapTable->pInfos[island].musicId;
    const MusicId palaceTrack = pMapTable->pInfos[palace].musicId;
    const std::string trackPath = fmt::format("music/{}.mp3", std::to_underlying(palaceTrack));
    ASSERT_FALSE(dfs->exists(trackPath)); // Escaton's Palace names a track that MM8 doesn't ship.
    createClassProfileHero(game);
    game.teleportTo(island, Vec3f(9316, 9386, 1792), 0);
    game.goToGame();
    ASSERT_EQ(pAudioPlayer->playingMusicTrack(), islandTrack);
    const Blob shipped = dfs->read(fmt::format("music/{}.mp3", std::to_underlying(islandTrack)));
    MemoryFileSystem overlay("palace-music");
    overlay.write(trackPath, shipped.subBlob(0, 10000)); // Nine frames and part of a tenth, less than the second a track buffers as it starts.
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
    EXPECT_EQ(playing, tape(islandTrack, palaceTrack));
    EXPECT_EQ(screens.back(), SCREEN_GAME);
}

GAME_TEST(MM8Media, WaitingUntilDawnKeepsTheIslandTrackPlaying) {
    // Night and a new day on the same map leave its music alone. The map's track plays on and nothing new is asked
    // for, also while the island's greeting, due at 10:00 during the wait, opens and closes.
    constexpr QuestBit greeted = static_cast<QuestBit>(232);
    engine->config->debug.NoActors.setValue(true); // No monster may wake the party.
    createClassProfileHero(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    auto days = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    auto speaker = tapes.custom([] { return current_screen_type == SCREEN_NPC_DIALOGUE ? speakingNpcId : 0; });
    auto greeting = tapes.questBit(greeted);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.pressGuiButton("Rest_Exit");
    game.tick(2); // ExitRest queues Escape for the following frame, and the clock running again opens the greeting.
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    test.stopTaping();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->uCurrentHour, 5);
    ASSERT_EQ(days.size(), 2);
    EXPECT_EQ(days[1], days[0] + 1);
    EXPECT_EQ(speaker, tape(0, 31, 0)); // S'ton.
    EXPECT_EQ(greeting, tape(false, true));
    EXPECT_TRUE(requests.flatten().empty());
    EXPECT_EQ(playing, tape(MusicId(4))); // Mapstats' Redbook Track column.
    EXPECT_EQ(paused, tape(false));
}

GAME_TEST(MM8Media, TheIslandTrackPausesInATavernAndPlaysOnOutside) {
    // A house pauses the map's track while it is open, and leaving the house lets the same track play on without
    // asking for it again.
    constexpr HouseId tavern = static_cast<HouseId>(107); // The Grog and Grub on Dagger Wound.
    createClassProfileHero(game);
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    pack_test::enterOutdoorHouse(game, "out01.odm", tavern);
    game.goToGame();
    test.stopTaping();
    EXPECT_TRUE(requests.flatten().empty());
    EXPECT_EQ(playing, tape(MusicId(4))); // Mapstats' Redbook Track column.
    EXPECT_EQ(paused, tape(false, true, false));
    EXPECT_CONTAINS(screens, SCREEN_HOUSE);
    EXPECT_EQ(screens.back(), SCREEN_GAME);
}

GAME_TEST(MM8Media, MusicStaysMutedAcrossFocusReturnAndResumesAtNonzeroVolume) {
    // Returning focus resumed the muted music stream before the player raised its volume.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2); // The game stops before the menu draws.
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2); // The pause menu applies its queued action after it draws.
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);

    const MusicId islandTrack = pMapTable->pInfos[pMapTable->GetMapInfo("out01.odm")].musicId;
    auto &fix = engine->config->gameplay.FixMutedMusicResume;
    const bool initialFix = fix.value();
    ScopeGuard restore([&] { fix.setValue(initialFix); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        auto levels = tapes.config(engine->config->settings.MusicLevel);
        auto track = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
        auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
        auto pauses = tapes.musicPauses();
        auto requests = tapes.music();
        auto screens = tapes.screen();
        auto controls = tapes.hudQuads();
        test.startTaping();
        game.tick();
        ASSERT_EQ(track.back(), islandTrack);
        ASSERT_FALSE(paused.back());

        const int initialLevel = fixed ? 1 : 7;
        for (const auto &[x, level] : {std::pair(360, 0), std::pair(500, 7)}) {
            game.pressAndReleaseButton(BUTTON_LEFT, {x, 282});
            game.tick(2); // The volume change takes effect after the Controls screen draws.
            ASSERT_EQ(levels.back(), level);
            ASSERT_EQ(paused.back(), level == 0);

            // The inactive event loop waits for activation before it draws another frame.
            for (const auto type : {EVENT_WINDOW_DEACTIVATE, EVENT_WINDOW_ACTIVATE}) {
                auto event = std::make_unique<PlatformWindowEvent>();
                event->type = type;
                event->window = window;
                game.postEvent(std::move(event));
            }
            game.tick();
            EXPECT_EQ(paused.back(), fixed && level == 0);
        }
        EXPECT_EQ(levels, tape(initialLevel, 0, 7));
        EXPECT_EQ(track, tape(islandTrack));
        EXPECT_EQ(paused, tape(false, true, false));
        EXPECT_EQ(pauses.flatten(), tape(1, 1));
        EXPECT_TRUE(requests.flatten().empty());
        EXPECT_EQ(screens, tape(SCREEN_OPTIONS));
        EXPECT_CONTAINS(controls.flatten(), (DrawnQuad{"convol10", {356, 274}}));
        EXPECT_CONTAINS(controls.flatten(), (DrawnQuad{"convol80", {493, 274}}));
    }
}

GAME_TEST(MM8Media, NewGameReachesTheIslandWithoutAMovie) {
    // MM8 plays its intro only at startup. A new party goes from party creation straight to Dagger Wound, with no
    // movie in between, and the game starts with time and the island's track running.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    engine->config->debug.NoVideo.setValue(false);
    auto videos = tapes.videoRequests();
    auto screens = tapes.screen();
    auto scene = tapes.custom([] { return movieScene(); });
    auto maps = tapes.map();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // MM8 starts the game only once two skills are chosen and every point is spent.
    test.stopTaping();
    EXPECT_TRUE(videos.flatten().empty());
    EXPECT_MISSES(screens, SCREEN_VIDEO);
    EXPECT_EQ(maps.back(), island);
    EXPECT_EQ(scene.back(), std::tuple(SCREEN_GAME, false, false, false));
    EXPECT_EQ(playing.back(), pMapTable->pInfos[island].musicId);
    EXPECT_EQ(GetCurrentMenuID(), MENU_NONE);
}

GAME_TEST(MM8Media, RoomMovieStaysThroughSpaceAndAClickAndClosesWithTheHouse) {
    // Space and a click, which skip a fullscreen movie, leave a house and its room movie as they are. Escape closes
    // both, and the game comes back with time and music running.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoVideo.setValue(false);
    auto videos = tapes.videoRequests();
    auto scene = tapes.custom([] { return movieScene(); });
    auto houses = tapes.house();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
    const HouseId temple = static_cast<HouseId>(74);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 100, 100); // On the room movie, where a temple does nothing with a click.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(leaveHouseWithEscape(game));
    test.stopTaping();
    EXPECT_EQ(videos.flatten(), tape<std::string>("ltemple"));
    EXPECT_EQ(scene, tape(std::tuple(SCREEN_GAME, false, false, false), std::tuple(SCREEN_HOUSE, true, true, true),
                          std::tuple(SCREEN_GAME, false, false, false)));
    EXPECT_EQ(houses, tape(HOUSE_INVALID, temple, HOUSE_INVALID));
}

GAME_TEST(MM8Media, LairLeverMovieReturnsToTheGameWithTimeAndMusicRunning) {
    // After the Balthazar Lair lever's movie, skipped or played to its end, time stood still and the music stayed
    // off. The lever's script goes on after the movie, and the party is back in the game with both running.
    const QuestBit rescue = static_cast<QuestBit>(30); // Rescue the minotaurs trapped in their lair.
    for (MovieExit exit : {MovieExit::Escape, MovieExit::Space, MovieExit::Click, MovieExit::End}) {
        SCOPED_TRACE(static_cast<int>(exit));
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        createClassProfileHero(game);
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.NoVideo.setValue(false);
        pParty->_questBits.set(rescue); // The quest comes from Ravage Roaming, outside the lair.
        game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(1, -100, -85), 271); // Where the out08 door leaves the party.
        game.goToGame();
        const MapId lair = engine->_currentLoadedMapId;
        ASSERT_EQ(pAudioPlayer->playingMusicTrack(), pMapTable->pInfos[lair].musicId);

        auto videos = tapes.videoRequests();
        auto scene = tapes.custom([] { return movieScene(); });
        auto quest = tapes.questBit(rescue);
        auto pulled = tapes.custom([=] { return mapVariable(lair, 9); });
        auto quads = tapes.hudQuads();
        test.startTaping();
        game.tick();
        clickEvent(game, 22); // The quest bit goes before the movie, the lever's map variable after it.
        ASSERT_EQ(current_screen_type, SCREEN_VIDEO);
        EXPECT_CONTAINS(quads.back(), [](const DrawnQuad &quad) { return quad.texture.empty(); });
        leaveMovie(game, exit);
        test.stopTaping();
        EXPECT_EQ(videos.flatten(), tape<std::string>("savemino"));
        EXPECT_EQ(scene, tape(std::tuple(SCREEN_GAME, false, false, false), std::tuple(SCREEN_VIDEO, true, true, true),
                              std::tuple(SCREEN_GAME, false, false, false)));
        EXPECT_EQ(quest, tape(true, false));
        EXPECT_EQ(pulled, tape<std::optional<int>>(0, 1));
        EXPECT_EQ(GetCurrentMenuID(), MENU_NONE);
    }
}

GAME_TEST(MM8Media, DragonsRevengeReturnsToDeftclawWithHisReply) {
    // Giving Deftclaw Redreaver the egg shows a movie. Skipping it with a key or a click brings back his cavern and
    // its room movie with time and music still stopped, and his reply to the movie is shown there. Leaving the
    // cavern starts both again.
    const HouseId cavern = static_cast<HouseId>(178); // Dragon Leader's Cavern, through the D17 door.
    const QuestBit asked = static_cast<QuestBit>(33); // Deftclaw has asked for the egg.
    const QuestBit allied = static_cast<QuestBit>(22); // The party is allied with the dragons.
    const ItemId egg = static_cast<ItemId>(605);
    for (MovieExit exit : {MovieExit::Escape, MovieExit::Space, MovieExit::Click}) {
        SCOPED_TRACE(static_cast<int>(exit));
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        createClassProfileHero(game);
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.NoVideo.setValue(false);
        pParty->_questBits.set(asked);
        pNPCStats->pNPCData[21].dialogue_1_evt_id = 49; // What Deftclaw's Alliance topic swaps itself for.
        ASSERT_TRUE(pParty->pCharacters[0].inventory.add(effect_test::nativeItem(egg)));
        game.teleportTo(pMapTable->GetMapInfo("d17.blv"), Vec3f(223, -8, 170), 191); // Where the out05 door leaves the party.
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(enterIndoorHouseWithSpace(game, cavern));
        const auto deftclaw = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[21], &HouseNpcDesc::npc);
        ASSERT_NE(deftclaw, houseNpcs.end());
        if (currentHouseNpc != deftclaw - houseNpcs.begin()) {
            game.pressGuiButton(fmt::format("House_Npc{}", deftclaw - houseNpcs.begin()));
            game.tick();
        }
        const std::string room = houseAnimation(houseTable[cavern].uAnimationID).video_name;
        const std::string reply = pNPCTopics[860 - 1].pText; // Global event 49 shows message 860 after the movie.

        auto videos = tapes.videoRequests();
        auto scene = tapes.custom([] { return movieScene(); });
        auto replied = tapes.custom([reply] { return current_screen_type == SCREEN_HOUSE && current_npc_text == reply; });
        auto quest = tapes.questBit(allied);
        auto eggs = tapes.totalItemCount(egg);
        auto quads = tapes.hudQuads();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1));
        ASSERT_EQ(current_screen_type, SCREEN_VIDEO);
        EXPECT_CONTAINS(quads.back(), [](const DrawnQuad &quad) { return quad.texture.empty(); });
        leaveMovie(game, exit);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        game.goToGame();
        test.stopTaping();
        EXPECT_EQ(videos.flatten(), tape<std::string>("dragonsrevenge", room));
        EXPECT_EQ(scene, tape(std::tuple(SCREEN_HOUSE, true, true, true), std::tuple(SCREEN_VIDEO, true, true, true),
                              std::tuple(SCREEN_HOUSE, true, true, true), std::tuple(SCREEN_GAME, false, false, false)));
        EXPECT_EQ(replied, tape(false, true, false));
        EXPECT_EQ(quest, tape(false, true));
        EXPECT_EQ(eggs, tape(1, 0));
    }
}
