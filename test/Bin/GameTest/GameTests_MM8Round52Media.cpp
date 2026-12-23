#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Data/TileEnumFunctions.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8ItemUse.h"
#include "Engine/MM8/MM8ServiceFeedback.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIGameOver.h"
#include "GUI/UI/UIHouses.h"

#include "Library/Random/RandomEngine.h"
#include "Library/Vid/VidReader.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/GameMovieArchives.h"
#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"

class HouseMovieFrameProbe final : public IMovie {
 public:
    explicit HouseMovieFrameProbe(PMovie movie) : _movie(std::move(movie)) {}

    virtual unsigned int GetWidth() const override { return _movie->GetWidth(); }
    virtual unsigned int GetHeight() const override { return _movie->GetHeight(); }
    virtual bool Play(bool loop) override { return _movie->Play(loop); }
    virtual bool Stop() override { return _movie->Stop(); }
    virtual bool IsPlaying() const override { return _movie->IsPlaying(); }
    virtual std::string GetFormat() override { return _movie->GetFormat(); }
    virtual void PlayBink() override { _movie->PlayBink(); }
    virtual bool prepare() override { return _movie->prepare(); }
    virtual bool renderFrame() override { return _movie->renderFrame(); }

    virtual Blob GetFrame() override {
        Blob frame = _movie->GetFrame();
        if (frame && frame.data() != _lastFrame.data()) {
            _lastFrame = Blob::share(frame);
            ++_decodedFrames;
        }
        return frame;
    }

    int decodedFrames() const { return _decodedFrames; }

 private:
    PMovie _movie;
    Blob _lastFrame;
    int _decodedFrames = 0;
};

static auto endingScene() {
    // What the player is looking at, whether a movie is open, and whether time is stopped.
    return std::tuple(current_screen_type, pMovie_Track != nullptr, gameTimer->isPaused());
}

static std::vector<std::pair<std::string, EvtProgram>> nativeEventPrograms() {
    // global.evt and the evt file of every map in mapstats.txt.
    std::vector<std::pair<std::string, EvtProgram>> result;
    result.emplace_back("global.evt", EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8));
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm") && !file.ends_with(".blv"))
            continue;
        const std::string evt = ascii::toLower(file.substr(0, file.size() - 4)) + ".evt";
        result.emplace_back(evt, EvtProgram::load(engine->resources()->eventsData(evt), GameTitle::MM8));
    }
    return result;
}

static bool soundResolves(SoundId id) {
    SoundInfo *info = pSoundList->soundInfo(id);
    return info && !pAudioPlayer->LoadSound(info->name).empty();
}

static std::set<int> unresolvedSounds(const std::vector<SoundId> &sounds) {
    // Ids without a sound record, or whose record names a sample audio.snd doesn't ship.
    std::set<int> result;
    for (SoundId sound : sounds)
        if (!soundResolves(sound))
            result.insert(std::to_underlying(sound));
    return result;
}

static void spawnStriker(EngineController &game, int damageDice, MonsterSpecialAttack specialAttack) {
    // A monster next to the party that only strikes in melee, for damageDice d10.
    Actor *striker = game.spawnMonster(pParty->pos + Vec3f(150, 0, 0), static_cast<MonsterId>(1), SPAWN_STATIONARY);
    striker->monsterInfo.aiType = MONSTER_AI_NORMAL;
    striker->monsterInfo.level = 255;
    striker->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    striker->monsterInfo.attack1DamageDiceRolls = damageDice;
    striker->monsterInfo.attack1DamageDiceSides = 10;
    striker->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    striker->monsterInfo.attack2Chance = 0;
    striker->monsterInfo.specialAttackType = specialAttack;
    striker->monsterInfo.specialAttackLevel = 1; // Level 255 makes every hit try its special attack.
    striker->monsterInfo.spell1UseChance = 0;
    striker->monsterInfo.spell2UseChance = 0;
}

GAME_TEST(MM8Round52Media, MediaLedgerMatchesTheRuntime) {
    // Every movie, track and sound that MM8's engine calls and data tables name resolves to a shipped file, except the
    // shipped gaps the private media ledger lists. The counts are the ledger's.
    const auto archives = gameMovieArchivePaths(GameTitle::MM8);
    EXPECT_EQ(VidReader(dfs->read(archives[0])).ls().size(), 91);
    EXPECT_EQ(VidReader(dfs->read(archives[1])).ls().size(), 51);
    for (std::string_view movie : {"3dologo", "new world logo", "jvc", "Intro", "losegame", "wingame"})
        EXPECT_TRUE(pMediaPlayer->hasHouseMoviePayload(movie)) << movie;

    auto programs = nativeEventPrograms();
    EXPECT_EQ(programs.size(), 62);
    using MovieStep = std::tuple<std::string, int, int, std::string>;
    std::set<MovieStep> scriptMovies;
    const std::set<MovieStep> expectedMovies = {
        {"d06.evt", 451, 3, "Subcut"},
        {"d19.evt", 131, 10, "skeltrans"},
        {"d19.evt", 201, 22, "nightshade"},
        {"d24.evt", 22, 28, "savemino"},
        {"global.evt", 49, 9, "dragonsrevenge"},
        {"global.evt", 64, 9, "dragonhunters"},
        {"out02.evt", 75, 14, "confluxkey"},
        {"out03.evt", 197, 5, "overrept"},
    };
    int soundSteps = 0;
    std::set<SoundId> scriptSounds;
    for (auto &[file, program] : programs) {
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_ShowMovie)) {
            const std::string movie = trimRemoveQuotes(program.instruction(trigger.eventId, trigger.eventStep).str);
            EXPECT_TRUE(pMediaPlayer->hasHouseMoviePayload(movie)) << movie;
            EXPECT_TRUE(scriptMovies.emplace(file, trigger.eventId, trigger.eventStep, movie).second);
        }
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_PlaySound)) {
            ++soundSteps;
            scriptSounds.insert(program.instruction(trigger.eventId, trigger.eventStep).data.sound_descr.sound_id);
        }
    }
    EXPECT_EQ(scriptMovies, expectedMovies);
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

GAME_TEST(MM8Round52Media, SoundFamiliesMatchTheLedger) {
    // Every spell, interface, item and footstep sound MM8 plays resolves to a shipped sample, except the gaps the
    // private media ledger lists. MM8 has no weather sound. Its ambient sounds are the decoration and script sounds
    // that MediaLedgerMatchesTheRuntime checks.
    std::vector<SoundId> spells;
    for (int native = 1; native < mm8::kSpellRowCount; ++native)
        if (std::optional<SpellId> spell = mm8::engineSpell(native))
            spells.push_back(soundForSpell(*spell));
    EXPECT_EQ(spells.size(), 111);
    EXPECT_EQ(unresolvedSounds(spells), std::set<int>());
    const auto hasImpact = [](SoundId cast) { return soundResolves(static_cast<SoundId>(std::to_underlying(cast) + 1)); };
    EXPECT_EQ(std::ranges::count_if(spells, hasImpact), 25);
    const mm8::CannonCompatibility cannon = mm8::cannonCompatibility(mm8::CannonCompatibilityPolicy::SelectedGog);
    EXPECT_EQ(unresolvedSounds({spellFailSound(), soundForSpell(SPELL_DRAGON_RANGED_ATTACK), soundForSpell(SPELL_MM8_CANNONBALL),
                                static_cast<SoundId>(cannon.impactSound)}),
              std::set<int>{3}); // MM8's dsounds.bin has no record for the cannon's cast sound.

    std::vector<SoundId> cues;
    for (int cue = 0; cue <= std::to_underlying(INTERFACE_SOUND_QUEST); ++cue)
        cues.push_back(mm8::nativeInterfaceSound(static_cast<InterfaceSound>(cue)));
    for (int sound = std::to_underlying(SOUND_bricks_down); sound <= std::to_underlying(SOUND_wall_up); ++sound)
        cues.push_back(mm8::nativeArcomageSound(static_cast<SoundId>(sound)));
    EXPECT_EQ(cues.size(), 25);
    EXPECT_EQ(unresolvedSounds(cues), std::set<int>());
    std::vector<SoundId> sharedCues = {
        mm8::kTempleHealingSound, mm8::kRestEncounterSound, mm8::kEventRewardSound, SOUND_error, SOUND_StartMainChoice02,
        SOUND_SelectingANewCharacter};
    for (SoundId sound : {SOUND_chimes, SOUND_teleport, SOUND_star1, SOUND_star2, SOUND_star4, SOUND_eradicate,
                          SOUND_eleccircle})
        sharedCues.push_back(mm8::nativeSharedSound(sound));
    EXPECT_EQ(unresolvedSounds(sharedCues), std::set<int>());
    EXPECT_EQ(mm8::nativeSharedSound(SOUND_48), SOUND_Invalid); // MM8 opens the spellbook with the book sound alone.

    const std::vector<SoundId> items = {
        mm8::kAmuletSound, mm8::kAmuletCurseSound, mm8::fluteSound(true), mm8::fluteSound(false), SOUND_fireBall,
        SOUND_swing_with_blunt_weapon01, SOUND_swing_with_sword01, SOUND_swing_with_sword02, SOUND_swing_with_axe01,
        SOUND_swing_with_axe03, SOUND_shoot_bow01, SOUND_swing_with_blunt_weapon03, SOUND_shoot_blaster01,
        SOUND_dull_armor_strike1, SOUND_dull_armor_strike2, SOUND_dull_armor_strike3, SOUND_dull_strike,
        SOUND_metal_armor_strike1, SOUND_metal_armor_strike2, SOUND_metal_armor_strike3, SOUND_metal_vs_metal01h};
    EXPECT_EQ(unresolvedSounds(items), std::set<int>());

    std::vector<SoundId> steps = {SOUND_RunWood, SOUND_RunCarpet, SOUND_RunWaterIndoor, SOUND_WalkWood, SOUND_WalkCarpet,
                                  SOUND_WalkWaterIndoor};
    for (Tileset tileset : {TILESET_INVALID, TILESET_GRASS, TILESET_SNOW, TILESET_DESERT, TILESET_DIRT, TILESET_WATER,
                            TILESET_BADLANDS, TILESET_SWAMP, TILESET_COBBLE_ROAD})
        for (bool running : {false, true})
            steps.push_back(walkSoundForTileset(tileset, running));
    EXPECT_EQ(std::set<SoundId>(steps.begin(), steps.end()).size(), 22);
    EXPECT_EQ(unresolvedSounds(steps), std::set<int>());
    // Landing in water and a projectile's splash.
    EXPECT_EQ(unresolvedSounds({mm8::nativeSharedSound(SOUND_splash)}), std::set<int>());

    std::set<int> weatherNames;
    for (int id = 1; id <= 0xFFFF; ++id) {
        const SoundInfo *info = pSoundList->soundInfo(static_cast<SoundId>(id));
        if (!info)
            continue;
        const std::string name = ascii::toLower(info->name);
        for (std::string_view word : {"rain", "storm", "thunder", "lightning", "snow", "wind", "hail"})
            if (name.find(word) != std::string::npos)
                weatherNames.insert(id);
    }
    // Footsteps on snow, a decoration's wind, the thunderbird's four sounds, Lightning Bolt and Life Drain.
    EXPECT_EQ(weatherNames, std::set<int>({58, 97, 300, 1380, 1381, 1382, 1383, 11060, 20000}));
}

GAME_TEST(MM8Round52Media, EndingPlaysTheWinMovieBeforeTheCertificate) {
    // The winner certificate was already drawn and saved while the ending movie was still playing.
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const QuestBit ended = static_cast<QuestBit>(228); // Ravenshore's arrival script sets it right before the certificate.
    auto &fix = engine->config->gameplay.FixMM8EndingCertificateOrder;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (const auto &[fixed, skip] : {std::pair{true, true}, std::pair{true, false}, std::pair{false, true}}) {
        SCOPED_TRACE(fmt::format("fixed={} skip={}", fixed, skip));
        test.prepareForNextTest();
        fix.setValue(fixed);
        const auto playTheEnding = [&] {
            createClassProfileHero(game);
            engine->config->debug.NoVideo.setValue(false);
            // Ravenshore's arrival script plays the ending for a party with the first bit and without the second.
            pParty->_questBits.set(static_cast<QuestBit>(56));
            pParty->_questBits.reset(ended);

            auto videos = tapes.videoRequests();
            auto screens = tapes.screen();
            auto finished = tapes.questBit(ended);
            auto experience = tapes.totalExperience();
            auto text = tapes.allGUIWindowsText();
            auto certificate = tapes.custom([] { return ufs->exists("MM8_Win.Pcx"); });
            const std::string heading = localization->str(LSTR_CONGRATULATIONS);
            test.startTaping();
            game.tick();
            game.teleportTo(ravenshore, Vec3f(12894, -12153, 257), 270);
            ASSERT_EQ(endingScene(), std::tuple(SCREEN_VIDEO, true, true));
            EXPECT_EQ(certificate, fixed ? tape(false) : tape(false, true));
            EXPECT_EQ(text.flatten().contains(heading), !fixed);
            if (skip) {
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game.tick();
            } else {
                for (int frame = 0; frame < 2000 && current_screen_type == SCREEN_VIDEO; ++frame)
                    game.tick(); // Each tick shows the movie's next frame, at the movie's own pace.
            }
            ASSERT_EQ(endingScene(), std::tuple(SCREEN_GAMEOVER_WINDOW, false, true));
            if (!certificate.back())
                game.tick(); // The certificate renders into its image after presenting the last movie frame.
            EXPECT_EQ(certificate, tape(false, true));
            EXPECT_TRUE(text.flatten().contains(heading));
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            EXPECT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
            EXPECT_EQ(experience.size(), 1); // The rest of the ending's script pays the party once the certificate closes.
            game.tick(51); // The certificate ignores input for its first five seconds.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            test.stopTaping();
            EXPECT_EQ(videos.flatten(), tape<std::string>("wingame"));
            EXPECT_CONTAINS(screens, SCREEN_VIDEO);
            EXPECT_EQ(screens.back(), SCREEN_GAMEOVER_WINDOW); // The farewell follows the rest of the ending's script.
            EXPECT_EQ(finished, tape(false, true));
            EXPECT_EQ(experience.delta(), 100000 * static_cast<int64_t>(pParty->pCharacters.size()));
        };
        playTheEnding();
        if (pGameOverWindow)
            game.goToGame(); // Keys close the certificate, then the farewell, which takes the party to Ravenshore.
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
        auto status = tapes.statusBar();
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
        EXPECT_TRUE(status.contains(localization->str(LSTR_ONCE_AGAIN_YOUVE_CHEATED_DEATH)));
        EXPECT_EQ(endingScene(), std::tuple(SCREEN_GAME, false, false));
    }
}

GAME_TEST(MM8Round52Media, OnlyAboutOneHitInNineIsVoiced) {
    // MM8 characters groaned even when the damage voice roll was just above the native threshold.
    class DamageVoiceRolls : public RandomEngine {
     public:
        virtual float randomFloat() override { return 0; }
        virtual int random(int bound) override { return peek(bound); }
        virtual int peek(int bound) const override { return bound == 100 ? percentile : 0; }
        virtual void seed(int) override {}

        int percentile = 0;
    } rolls;
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(noDamage));
    engine->config->debug.NoDamage.setValue(true);
    const SoundId firstGroan = static_cast<SoundId>(4998 + 2 * (15 + 50 * pParty->pCharacters[0].uVoiceID));
    const auto isGroan = [firstGroan](SoundId sound) {
        return sound == firstGroan || std::to_underlying(sound) == std::to_underlying(firstGroan) + 1;
    };
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    const auto hits = [&] { return std::ranges::count(speeches.flatten(), SPEECH_DAMAGED); };
    test.startTaping();
    game.tick();
    spawnStriker(game, 10, SPECIAL_ATTACK_NONE);
    const ScopedRollback<RandomEngine *> voiceRolls(&vrng, &rolls);
    for (const auto [hit, percentile] : {std::pair{1, 10}, std::pair{2, 11}}) {
        SCOPED_TRACE(percentile);
        rolls.percentile = percentile;
        pAudioPlayer->stopVoiceSounds(); // The mixer advances on wall time, independently of the combat frames.
        for (int frame = 0; frame < 4000 && hits() < hit; ++frame)
            game.tick();
        ASSERT_EQ(hits(), hit);
        EXPECT_EQ(sounds.flatten().filter(isGroan), tape(firstGroan));
    }
    test.stopTaping();
}

GAME_TEST(MM8Round52Media, CurseSoundsWithMM8sOwnSample) {
    // A monster's curse played MM7's number for its sound, which names no sound in MM8, so the curse landed silently.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    spawnStriker(game, 1, SPECIAL_ATTACK_CURSE);
    auto sounds = tapes.sounds();
    auto condition = charTapes.condition(0);
    test.startTaping();
    for (int frame = 0; frame < 2000 && !pParty->pCharacters[0].conditions.has(CONDITION_CURSED); ++frame)
        game.tick(); // The monster strikes until a curse gets past the hero's saving throw.
    test.stopTaping();
    EXPECT_EQ(condition, tape(CONDITION_GOOD, CONDITION_CURSED));
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(154)); // MM8's star1.
}

GAME_TEST(MM8Round52Media, KeyResetChimesWithMM8sOwnSample) {
    // Resetting the keys to their defaults played MM7's number for the chimes, which names no sound in MM8.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.pressGuiButton("KeyBinding_Default");
    game.tick(2); // The menu handles a click's message at the start of the frame after the click.
    test.stopTaping();
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(152)); // MM8's chimes.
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
    auto videos = tapes.videoRequests();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterAuthoredPromotionHouse(game));
    test.stopTaping();
    ASSERT_EQ(videos.flatten(), tape<std::string>("cquixote"));

    auto scene = tapes.custom([] { return endingScene(); });
    auto classes = tapes.custom([] { return pParty->pCharacters[0].classType; });
    auto movies = tapes.custom([] { return pMovie_Track; });
    auto playing = tapes.custom([] { return pMediaPlayer->IsMoviePlaying(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pressPromotionChoice(game, initialPromotionTopic));
    test.stopTaping();
    EXPECT_EQ(videos.flatten(), tape<std::string>("cquixote"));
    EXPECT_EQ(scene, tape(std::tuple(SCREEN_HOUSE, true, true)));
    EXPECT_EQ(classes, tape(CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION));
    EXPECT_NE(movies.front(), nullptr);
    EXPECT_EQ(movies.size(), 1u);
    EXPECT_EQ(playing, tape(true));
}

GAME_TEST(MM8Round52Media, ClickingAHouseTopicKeepsTheRoomMovieAdvancing) {
    // Clicking the delivery introduction could restart the room movie.
    constexpr HouseId deliveryHouse = static_cast<HouseId>(173);
    constexpr int questGiver = 1;

    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoVideo.setValue(false);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", deliveryHouse));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, questGiver));
    ASSERT_TRUE(pMediaPlayer->IsMoviePlaying());
    auto movie = std::make_shared<HouseMovieFrameProbe>(pMovie_Track);
    pMovie_Track = movie;

    const std::string reply = pNPCTopics[8 - 1].pText;
    auto replied = tapes.custom([reply] { return current_npc_text == reply; });
    auto offered = tapes.custom([] { return pNPCStats->pNPCData[questGiver].dialogue_2_evt_id; });
    auto scene = tapes.custom([] { return endingScene(); });
    auto videos = tapes.videoRequests();
    auto frames = tapes.custom([movie] { return pMovie_Track == movie ? movie->decodedFrames() : -1; });
    const auto waitForFrame = [&](int next) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (frames.back() >= 0 && frames.back() < next && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10)); // The decoder paces room frames against wall time.
            game.tick();
        }
    };

    test.startTaping();
    game.tick();
    waitForFrame(2);
    ASSERT_EQ(frames.back(), 2);
    ASSERT_NO_FATAL_FAILURE(pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_2));
    EXPECT_EQ(replied, tape(false, true));
    EXPECT_EQ(offered, tape(8u, 21u));
    EXPECT_TRUE(videos.flatten().empty());
    ASSERT_GE(frames.back(), 2);
    const int nextFrame = frames.back() + 1;
    waitForFrame(nextFrame);
    test.stopTaping();

    EXPECT_EQ(frames.back(), nextFrame);
    EXPECT_EQ(scene, tape(std::tuple(SCREEN_HOUSE, true, true)));
}
