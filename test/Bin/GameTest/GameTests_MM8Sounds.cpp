#include <functional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM6SideQuests.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/TileTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"

#include "Io/KeyboardActionMapping.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Merging/MergingFileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

static constexpr SoundId kMM8Gold = static_cast<SoundId>(133); // MM8's "gold01".
static constexpr SoundId kMM8Fizzle = static_cast<SoundId>(136); // MM8's "fizzle".
static constexpr SoundId kMM8TurnPageUp = static_cast<SoundId>(137); // MM8's "TurnPageU".
static constexpr SoundId kMM8TurnPageDown = static_cast<SoundId>(138); // MM8's "TurnPageD".
static constexpr SoundId kMM8EndTurnBased = static_cast<SoundId>(139); // MM8's "batlleen".
static constexpr SoundId kMM8StartTurnBased = static_cast<SoundId>(140); // MM8's "batllest".
static constexpr SoundId kMM8OpenChest = static_cast<SoundId>(141); // MM8's "openchest0101".
static constexpr SoundId kMM8OpenBook = static_cast<SoundId>(163); // MM8's "openbook".
static constexpr SoundId kMM8CloseBook = static_cast<SoundId>(164); // MM8's "closebook".
static constexpr SoundId kMM8AlarmBell = static_cast<SoundId>(200); // MM8's "Alarm Bell 1b", MM7's gold01 number.
static constexpr SoundId kMM8Quest = static_cast<SoundId>(205); // MM8's "quest", MM7's TurnPageD number.

static Vec3f terrainStripWest(const std::function<bool(int)> &matches) {
    // The middle of a gentle inland tile with ten more matching tiles east of it.
    for (int y = 24; y < 104; ++y) {
        for (int x = 24; x < 94; ++x) {
            bool strip = true;
            for (int dx = -1; dx <= 10 && strip; ++dx)
                strip = matches(pOutdoor->pTerrain.tileIdByGrid({x + dx, y}));
            const Vec2i corner = gridToWorld({x, y});
            Vec3f start(corner.x + 256, corner.y - 256, 0);
            start.z = pOutdoor->pTerrain.heightByPos(start);
            if (strip && !pOutdoor->pTerrain.isSlopeTooHighByPos(start))
                return start;
        }
    }
    throw Exception("No terrain strip matches");
}

static HouseId firstMapTemple() {
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (houseTable[house].uType == HOUSE_TYPE_TEMPLE)
            return house;
    }
    throw Exception("Dagger Wound has no temple door");
}

static void enterAndLeaveTurnBasedMode(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    for (int i = 0; i < 100 && pParty->bTurnBasedModeOn; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Enter is ignored while a monster holds the turn.
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
}

static AccessibleVector<SoundId> turnBasedCues(const TestMultiTape<SoundId> &sounds) {
    return sounds.flatten().filter([](SoundId id) {
        return id == kMM8StartTurnBased || id == kMM8EndTurnBased || id == SOUND_StartTurnBasedMode || id == SOUND_EndTurnBasedMode;
    });
}

static void createVampireHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_VAMPIRE; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) { // The first map greets the party.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void askToQuit(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("GameMenu_Quit");
    game.tick(2); // The menu handles the queued click after its first presented frame.
}

static AccessibleVector<SoundId> pageTurns(const TestMultiTape<SoundId> &sounds) {
    return sounds.flatten().filter([](SoundId id) {
        return id == kMM8TurnPageUp || id == kMM8TurnPageDown || id == SOUND_TurnPage1 || id == SOUND_TurnPage2;
    });
}

GAME_TEST(MM8Sounds, ControlsSlidersPlayNativePreviewCues) {
    // The Controls sliders requested three MM7 sounds that MM8 could not play.
    auto &fix = engine->config->gameplay.FixMM8VolumePreviewSounds;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2); // The game stops before the menu draws.
        ASSERT_EQ(current_screen_type, SCREEN_MENU);
        game.pressGuiButton("GameMenu_Controls");
        game.tick(2); // The menu handles the queued click after presenting.
        ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);

        auto sounds = tapes.sounds();
        auto music = tapes.config(engine->config->settings.MusicLevel);
        auto effects = tapes.config(engine->config->settings.SoundLevel);
        auto voice = tapes.config(engine->config->settings.VoiceLevel);
        test.startTaping();
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, {360, 282});
        game.tick(2); // The Controls screen applies the queued slider action after drawing.
        EXPECT_EQ(music.back(), 0);
        EXPECT_FALSE(sounds.flatten().contains(SoundId(150)));
        for (int y : {282, 212, 352}) {
            game.pressAndReleaseButton(BUTTON_LEFT, {500, y});
            game.tick(2); // Each slider change is queued until after the current frame.
        }
        EXPECT_EQ(music.back(), 7);
        EXPECT_EQ(effects.back(), 7);
        EXPECT_EQ(voice.back(), 7);
        EXPECT_EQ(sounds.flatten(), fixed ? tape(SoundId(150), SoundId(151), SoundId(5782)) : AccessibleVector<SoundId>());
        test.stopTaping();
    }
}

static AccessibleVector<SoundId> questChimes(const TestMultiTape<SoundId> &sounds) {
    return sounds.flatten().filter([](SoundId id) { return id == kMM8Quest || id == SOUND_quest; });
}

static void witnessOutdoorModelFootsteps(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const char *map, Vec3f position) {
    engine->config->debug.NoActors.setValue(true);
    engine->config->settings.AlwaysRun.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo(map), position, 0);
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    auto positions = tapes.custom([] { return pParty->pos; });
    auto onModel = tapes.custom([] { return pParty->floor_face_id >= 0 && pOutdoor->faces[pParty->floor_face_id].Visible(); });
    auto footsteps = tapes.custom([] { return pParty->currentWalkingSound; });
    auto tiles = tapes.custom([] { return pOutdoor->pTerrain.tileIdByGrid(worldToGrid(pParty->pos)); });
    auto samplePlaying = tapes.custom([] { return pAudioPlayer->isWalkingSoundPlays(); });
    auto &fix = engine->config->gameplay.FixOutdoorModelWalkSound;
    ASSERT_TRUE(fix.value());
    MM_AT_SCOPE_EXIT(fix.setValue(true));
    fix.setValue(false);
    test.startTaping();
    game.tick();
    game.pressKey(forward);
    game.tick();
    EXPECT_TRUE(samplePlaying.back());
    fix.setValue(true);
    game.tick();
    EXPECT_TRUE(samplePlaying.back());
    game.pressKey(PlatformKey::KEY_SHIFT);
    game.tick();
    EXPECT_TRUE(samplePlaying.back());
    game.releaseKey(forward);
    game.releaseKey(PlatformKey::KEY_SHIFT);
    game.tick();
    test.stopTaping();
    EXPECT_GT(positions.back().x, positions.front().x);
    EXPECT_EQ(onModel, tape(true));
    EXPECT_EQ(footsteps, tape(SOUND_Invalid, SOUND_RunWood, SOUND_WalkWood, SOUND_RunWood));
}

GAME_TEST(MM8Sounds, WalkingAndRunningOnTheOutdoorModelPlayDifferentFootsteps) {
    // Walking on an outdoor model used the running sample even while the party walked.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(witnessOutdoorModelFootsteps(game, test, tapes, "out01.odm", {3696, 11264, 1505}));
}

GAME_TEST(MM7InterfaceSounds, WalkingAndRunningOnTheOutdoorModelPlayDifferentFootsteps) {
    // Walking on an outdoor model used the running sample even while the party walked.
    game.startNewGame();
    ASSERT_NO_FATAL_FAILURE(witnessOutdoorModelFootsteps(game, test, tapes, "out02.odm", {7424, -18688, 545}));
}

GAME_TEST(MM6OutdoorSounds, WalkingAndRunningOnTheOutdoorModelPlayDifferentFootsteps) {
    // Walking on an outdoor model used the running sample even while the party walked.
    ASSERT_NO_FATAL_FAILURE(startMM6SideQuestGame(game));
    ASSERT_NO_FATAL_FAILURE(witnessOutdoorModelFootsteps(game, test, tapes, "oute3.odm", {-14200, -6952, 753}));
}

GAME_TEST(MM8Sounds, DaggerWoundTerrainPlaysItsOwnFootsteps) {
    // Dagger Wound's volcanic rock played the dirt footsteps instead of MM8's cooled lava ones.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    engine->config->debug.NoActors.setValue(true);
    engine->config->settings.AlwaysRun.setValue(false);
    const Vec3f dirt = terrainStripWest([](int tile) { return tile < 90; });
    const Vec3f rock = terrainStripWest([](int tile) { return tile >= 90 && pTileTable->tile(tile).sourceTileset == 3; });
    const PlatformKey forward = keyboardActionMapping->keyFor(INPUT_ACTION_MOVE_FORWARD);
    auto footsteps = tapes.custom([] { return pParty->currentWalkingSound; });
    auto tiles = tapes.custom([] { return pOutdoor->pTerrain.tileIdByGrid(worldToGrid(pParty->pos)); });
    test.startTaping();
    game.tick();
    for (const Vec3f &start : {dirt, rock}) {
        game.teleportTo(engine->_currentLoadedMapId, start, 0);
        game.pressKey(forward);
        game.tick();
        game.pressKey(PlatformKey::KEY_SHIFT);
        game.tick();
        game.releaseKey(forward);
        game.releaseKey(PlatformKey::KEY_SHIFT);
        game.tick();
    }
    EXPECT_EQ(tiles, tape(91, 1, 220)); // Grass at the start, then dirt and volcanic rock.
    EXPECT_EQ(footsteps, tape(SOUND_Invalid, SOUND_WalkDirt, SOUND_RunDirt, SOUND_WalkCooledLava, SOUND_RunCooledLava));
}

GAME_TEST(MM8Sounds, AHitPlaysTheMonsterPainCueAndTheWeaponSwing) {
    // A real melee hit makes the target's native pain sound as well as the party's unarmed swing.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    const int target = game.spawnMonster(pParty->pos + Vec3f(0, 200, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    pActors[target].hp = 1000;
    pActors[target].monsterInfo.ac = 0;
    auto hp = actorTapes.hp(target);
    auto state = actorTapes.aiState(target);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pointMouseAtActor(target);
    for (int frame = 0; frame < 20 && hp.size() == 1; ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    test.stopTaping();
    EXPECT_LT(hp.delta(), 0);
    EXPECT_CONTAINS(state, InPain);
    EXPECT_CONTAINS(sounds.flatten(), SOUND_swing_with_blunt_weapon01);
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(1012));
}

GAME_TEST(MM8Sounds, TempleDonationPlaysTheCoinSound) {
    // MM8 rang an alarm bell instead of the coin sound when the party paid gold.
    createClassProfileHero(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const HouseId temple = firstMapTemple();
    pack_test::enterOutdoorHouse(game, "out01.odm", temple);
    const int price = houseTable[temple].fPriceMultiplier;
    ASSERT_GE(pParty->GetGold(), price);
    auto gold = tapes.gold();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    pack_test::pressHouseDialogue(game, DIALOGUE_TEMPLE_DONATE);
    EXPECT_EQ(gold.delta(), -price);
    EXPECT_CONTAINS(sounds.flatten(), kMM8Gold);
    EXPECT_MISSES(sounds.flatten(), kMM8AlarmBell);
}

GAME_TEST(MM8Sounds, TurnBasedTogglePlaysTheBattleCues) {
    // MM8 entered and left turn-based mode in silence.
    createClassProfileHero(game);
    auto turnBased = tapes.turnBasedMode();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    enterAndLeaveTurnBasedMode(game);
    EXPECT_EQ(turnBased, tape(false, true, false));
    EXPECT_EQ(turnBasedCues(sounds), tape(kMM8StartTurnBased, kMM8EndTurnBased));
}

GAME_TEST(MM8Sounds, OpeningAChestPlaysTheChestSound) {
    // MM8 opened chests in silence.
    createClassProfileHero(game);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.tick();
    auto chest = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(chest, tape(-1, 0));
    EXPECT_CONTAINS(sounds.flatten(), kMM8OpenChest);
}

GAME_TEST(MM8Sounds, QuestBookPlaysTheBookSounds) {
    // MM8 opened and closed the quest book in silence.
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    EXPECT_EQ(sounds.flatten().filter([](SoundId id) { return id == kMM8OpenBook || id == kMM8CloseBook; }),
              tape(kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8Sounds, UndecodableBookSoundLeavesTheQuestBookWorking) {
    // An undecodable sound entry crashed the game when the quest book opened, instead of leaving that sound silent.
    createClassProfileHero(game);
    LodReader language(dfs->read("data/englishd.lod"));
    ASSERT_TRUE(language.exists("openbook.wav"));
    Blob damaged;
    BlobOutputStream stream(&damaged);
    LodWriter writer(&stream, language.info());
    for (const std::string &name : language.ls())
        writer.write(name, name == "openbook.wav" ? Blob::fromString("not a sound") : language.read(name));
    writer.close();
    stream.close();
    MemoryFileSystem overlay("undecodable-sound");
    overlay.write("data/englishd.lod", damaged);
    MergingFileSystem files({&overlay, dfs});
    const auto forgetBookSounds = [] {
        for (SoundId id : {kMM8OpenBook, kMM8CloseBook})
            pSoundList->soundInfo(id)->dataSource = nullptr; // A loaded sound is never read from the archive again.
    };
    ScopeGuard reopen([&] { forgetBookSounds(); pAudioPlayer->Initialize(); });
    ScopedRollback<FileSystem *> data(&dfs, &files);
    forgetBookSounds();
    pAudioPlayer->Initialize();

    auto screen = tapes.screen();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    EXPECT_EQ(sounds.flatten().filter([](SoundId id) { return id == kMM8OpenBook || id == kMM8CloseBook; }), tape(kMM8CloseBook));
}

GAME_TEST(MM8Sounds, RawSoundIdApiContractKeepsNativeIds) {
    // A raw sound id is already MM8's own, so 200 plays MM8's alarm bell and not the coin sound.
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.runGameRoutine([] { pAudioPlayer->playUISound(kMM8AlarmBell); });
    game.tick();
    EXPECT_CONTAINS(sounds.flatten(), kMM8AlarmBell);
    EXPECT_MISSES(sounds.flatten(), kMM8Gold);
}

GAME_TEST(MM8Sounds, SpellbookTabTurnsThePage) {
    // MM8 played its death or quest sample instead of a page turn when a spellbook tab opened a page.
    createVampireHero(game);
    ASSERT_EQ(pParty->pCharacters[0].mm8SpellbookPage, 10);
    ASSERT_GE(pParty->pCharacters[0].maxSkillMastery(SKILL_BODY), MASTERY_NOVICE);
    pParty->pCharacters[0].setSkillValue(SKILL_BODY, CombinedSkillValue::novice()); // Declared Body training.
    auto page = charTapes.custom(0, [](const Character &character) { return character.mm8SpellbookPage; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_School6"); // Leave the correctly initialized Vampire page for Body.
    game.tick();
    EXPECT_EQ(page, tape(10, 6));
    const AccessibleVector<SoundId> turns = pageTurns(sounds);
    ASSERT_EQ(turns.size(), 1u);
    EXPECT_CONTAINS(tape(kMM8TurnPageUp, kMM8TurnPageDown), turns.front()); // The page sound is a coin flip.
}

GAME_TEST(MM8Sounds, ClearingTheQuickSpellPlaysTheFizzle) {
    // MM8 played an unrelated sample instead of the fizzle when the quick spell button cleared the quick spell.
    createVampireHero(game);
    auto quickSpell = charTapes.custom(0, [](const Character &character) { return character.uQuickSpell; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    EXPECT_EQ(quickSpell, tape(SPELL_NONE));
    EXPECT_EQ(sounds.flatten().filter([](SoundId id) { return id == kMM8Fizzle || id == SOUND_fizzle; }), tape(kMM8Fizzle));
}

GAME_TEST(MM8Sounds, QuitConfirmationPlaysTheQuestChime) {
    // MM8 asked the player to confirm quitting in silence, because it has no sample at MM7's quest chime number.
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    askToQuit(game);
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU));
    EXPECT_EQ(questChimes(sounds), tape(kMM8Quest));
}

GAME_TEST(MM7InterfaceSounds, TurnBasedTogglePlaysTheVanillaCues) {
    // MM7 plays its own turn-based cues, not the ids MM8 moved them to.
    game.startNewGame();
    auto turnBased = tapes.turnBasedMode();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    enterAndLeaveTurnBasedMode(game);
    EXPECT_EQ(turnBased, tape(false, true, false));
    EXPECT_EQ(turnBasedCues(sounds), tape(SOUND_StartTurnBasedMode, SOUND_EndTurnBasedMode));
}

GAME_TEST(MM7InterfaceSounds, QuitConfirmationPlaysTheVanillaChime) {
    // MM7 plays its own quest chime when asking to confirm quitting, not the id MM8 moved it to.
    game.startNewGame();
    auto screen = tapes.screen();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    askToQuit(game);
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU));
    EXPECT_EQ(questChimes(sounds), tape(SOUND_quest));
}
