#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"

#include "Application/Startup/GameStarterOptions.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8HouseMovies.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/HouseTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Math/TrigLut.h"

#include "Library/FileSystem/Interface/FileSystem.h"

#include "Media/MediaPlayer.h"
#include "Media/Movie.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

GAME_TEST(MM8Media, NativeLogoPlaybackHandlesMultipleAudioTracks) {
    game.runGameRoutine([&] {
        // The native logo interleaves two audio tracks before its first video frame.
        // Exercise the playback demuxer, even though the harness skips automatic movies.
        auto movie = pMediaPlayer->loadFullScreenMovie("3dologo");
        ASSERT_NE(movie, nullptr);
        ASSERT_GT(movie->GetWidth(), 0u);
        ASSERT_GT(movie->GetHeight(), 0u);
        movie->Play();
        ASSERT_TRUE(movie->IsPlaying());
        const Blob frame = movie->GetFrame();
        EXPECT_GE(frame.size(), static_cast<size_t>(movie->GetWidth()) * movie->GetHeight() * 4);
        movie->Stop();
        EXPECT_FALSE(movie->IsPlaying());
    });
}

GAME_TEST(MM8Media, SingleFrameHouseMovieDecodesAndSurvivesRepeatedRoomUpdates) {
    game.runGameRoutine([&] {
        // Resolve the actual Troll promotion room through the selected house and executable tables.
        const auto &room = mm8::houseMovie(houseTable[static_cast<HouseId>(339)].uAnimationID);
        auto movie = pMediaPlayer->loadFullScreenMovie(room.name);
        ASSERT_NE(movie, nullptr);
        ASSERT_EQ(movie->GetWidth(), 460u);
        ASSERT_EQ(movie->GetHeight(), 344u);
        const size_t pixels = static_cast<size_t>(movie->GetWidth()) * movie->GetHeight() * 4;
        movie->Play();
        const Blob first = movie->GetFrame();
        ASSERT_GE(first.size(), pixels); // PTS zero is the only packet and must not be lost at EOF.
        movie->Stop();

        const bool noVideo = engine->config->debug.NoVideo.value();
        ScopeGuard restore([&] { pMediaPlayer->Unload(); engine->config->debug.NoVideo.setValue(noVideo); });
        engine->config->debug.NoVideo.setValue(false);
        ASSERT_TRUE(pMediaPlayer->tryOpenHouseMovie(room.name, true));
        for (int update = 0; update < 8; ++update) {
            pMediaPlayer->HouseMovieLoop();
            ASSERT_NE(pMovie_Track, nullptr);
            EXPECT_EQ(pMovie_Track->GetWidth(), 460u);
            EXPECT_EQ(pMovie_Track->GetHeight(), 344u);
            EXPECT_TRUE(pMovie_Track->IsPlaying());
            // No sleeps: each room update must reuse or restart the clip and retain a playable frame.
        }
    });
}

GAME_TEST(MM8Headless, PublicStartupRemainsClosedAndTestAdmissionRejectsNativeProfiles) {
    GameStarterOptions options;
    options.gameTitle = GameTitle::MM8;
    options.headless = true;
    options.dataPath = Path("/synthetic-mm8");
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "runtime is not implemented yet");
    options.mm8FoundationTest = true;
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "RAM-only user data");
    options.ramFsUserData = true;
    options.userPath = Path("/synthetic-native-profile");
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "RAM-only user data");
    options.userPath = Path();
    options.headless = false;
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "headless tests");
}

GAME_TEST(MM8Headless, EventTargetsUseOccupiedRosterSlots) {
    auto party = std::make_unique<Party>();
    constexpr std::array<size_t, 5> indexes = {49, 1, 7, 20, 2};
    party->pCharacters.setActiveRosterIds(indexes);
    for (Character &member : party->pCharacters)
        member.classType = CLASS_MM8_KNIGHT;
    party->setActiveCharacterIndex(-1);
    ScopedRollback restoreParty(&pParty, party.get());
    EvtInterpreter interpreter;
    const auto addTo = [&interpreter](EvtTargetCharacter who, int value) {
        EvtInstruction select(EVENT_ForPartyMember);
        select.who = who;
        EXPECT_EQ(interpreter.executeInstruction(select).type, EVT_FLOW_NEXT);
        EvtInstruction add(EVENT_Add);
        add.data.variable_descr.type = VAR_NumSkillPoints;
        add.data.variable_descr.value = value;
        EXPECT_EQ(interpreter.executeInstruction(add).type, EVT_FLOW_NEXT);
    };
    addTo(CHOOSE_PLAYER5, 7);
    EXPECT_EQ(party->pCharacters.rosterAt(2).uSkillPoints, 7);
    EvtInstruction compareClass(EVENT_Compare);
    compareClass.data.variable_descr.type = VAR_Class;
    compareClass.data.variable_descr.value = std::to_underlying(CLASS_MM8_KNIGHT);
    compareClass.target_step = 17;
    const EvtFlow classMatch = interpreter.executeInstruction(compareClass);
    EXPECT_EQ(classMatch.type, EVT_FLOW_JUMP);
    EXPECT_EQ(classMatch.target, 17);
    addTo(CHOOSE_PARTY, 3);
    for (size_t index : indexes)
        EXPECT_GE(party->pCharacters.rosterAt(index).uSkillPoints, 3);
    const int leaderBefore = party->pCharacters[0].uSkillPoints;
    const int lastBefore = party->pCharacters[4].uSkillPoints;
    for (int i = 0; i < 128; ++i)
        addTo(CHOOSE_RANDOM, 1);
    EXPECT_EQ(party->pCharacters[0].uSkillPoints, leaderBefore + 128); // An able leader takes every random pick.
    EXPECT_EQ(party->pCharacters[4].uSkillPoints, lastBefore);
    EXPECT_EQ(party->pCharacters.rosterAt(48).uSkillPoints, 0);
    constexpr std::array<size_t, 1> hero = {49};
    party->pCharacters.setActiveRosterIds(hero);
    const int before = party->pCharacters[0].uSkillPoints;
    for (int i = 0; i < 16; ++i) {
        addTo(CHOOSE_RANDOM, 1);
        addTo(CHOOSE_ACTIVE, 1);
    }
    EXPECT_EQ(party->pCharacters[0].uSkillPoints, before + 32);
    const int inactiveZeroBefore = party->pCharacters.rosterAt(0).uSkillPoints;
    addTo(CHOOSE_PLAYER5, 1); // The corrected default has no recipient for an unoccupied fixed slot.
    EXPECT_EQ(party->pCharacters[0].uSkillPoints, before + 32);
    EXPECT_EQ(party->pCharacters.rosterAt(0).uSkillPoints, inactiveZeroBefore);
    party->pCharacters.setActiveRosterIds({});
    EXPECT_THROW_MESSAGE(addTo(CHOOSE_RANDOM, 1), "empty party");
}

GAME_TEST(MM8Headless, NativeLootUsesMm8GoldAndArtifactIdentities) {
    auto party = std::make_unique<Party>();
    ScopedRollback restoreParty(&pParty, party.get());
    constexpr std::array preplaced = {510, 512, 532};
    std::array<bool, 43> seen = {};
    for (size_t i = 0; i < seen.size() - preplaced.size(); ++i) {
        Item item;
        ASSERT_TRUE(item.GenerateArtifact());
        const int index = std::to_underlying(item.itemId) - 500;
        ASSERT_GE(index, 0);
        ASSERT_LT(index, seen.size());
        EXPECT_FALSE(seen[index]);
        seen[index] = true;
        EXPECT_TRUE(party->mm8GeneratedArtifacts[index]);
    }
    Item exhausted;
    EXPECT_FALSE(exhausted.GenerateArtifact());
    EXPECT_EQ(exhausted.itemId, ITEM_NULL);
    for (int id : preplaced) {
        EXPECT_FALSE(seen[id - 500]);
        EXPECT_FALSE(party->mm8GeneratedArtifacts[id - 500]);
    }
    for (bool legacy : party->isArtifactGenerated)
        EXPECT_FALSE(legacy);
    for (int level = 1; level <= 6; ++level) {
        Item gold;
        gold.generateGold(static_cast<ItemTreasureLevel>(level));
        EXPECT_EQ(std::to_underlying(gold.itemId), 187 + (level - 1) / 2);
        EXPECT_TRUE(gold.isGold());
        EXPECT_TRUE(gold.IsIdentified());
        EXPECT_GT(gold.goldAmount, 0);
    }
}

GAME_TEST(MM8Headless, CreationWalksAndOpensHouse) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_TRUE(dfs->exists("data/englisht.lod"));
    ASSERT_TRUE(dfs->exists("mm8-rel.exe"));
    ASSERT_FALSE(dfs->exists("data/events.lod"));

    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 15);

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters[0].name, "atlas");
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    ASSERT_NE(pParty->pCharacters[0].GetSkillIdxByOrder(3), SKILL_INVALID);
    for (int attempt = 0; attempt < 30 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);

    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    EXPECT_EQ(pParty->uCurrentYear, 1172);
    EXPECT_GT(pParty->pCharacters[0].health, 0);
    for (int native = 0; native < mm8::kSkillCount; ++native) {
        if (pParty->pCharacters[0].getSkillValue(*mm8::engineSkill(native)) && mm8::creationItems()[native].item)
            EXPECT_TRUE(pParty->hasItem(static_cast<ItemId>(mm8::creationItems()[native].item)));
    }
    EXPECT_FALSE(ufs->exists("saves/autosave.mm7"));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(3560, 7696)); // The island's Party Start marker.
    EXPECT_EQ(pParty->_viewYaw, 0);
    EXPECT_EQ(pParty->_viewPitch, 0);
    expectOnFloor(0, -1, 544);

    const auto start = pParty->pos;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(20);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    EXPECT_GT((pParty->pos - start).xy().length(), 10);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const int yaw = pParty->_viewYaw;
    game.pressKey(PlatformKey::KEY_LEFT);
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_LEFT);
    game.tick();
    EXPECT_NE(pParty->_viewYaw, yaw) << fmt::format("screen={} state={} start=({},{},{}) end=({},{},{}) hp={}",
        std::to_underlying(current_screen_type), std::to_underlying(uGameState), start.x, start.y, start.z,
        pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->pCharacters[0].health);
    std::vector<std::pair<float, const BLVFace *>> doors;
    for (const BLVFace &face : pOutdoor->faces) {
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            !face.eventId || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        for (const auto &instruction : engine->_localEventMap.function(face.eventId))
            if (instruction.opcode == EVENT_SpeakInHouse)
                doors.emplace_back((face.boundingBox.center() - pParty->pos).length(), &face);
    }
    std::ranges::sort(doors, {}, &std::pair<float, const BLVFace *>::first);
    ASSERT_FALSE(doors.empty());
    const BLVFace &door = *doors.front().second;
    const Vec3f doorCenter = door.boundingBox.center();
    const Vec2f approach = doorCenter.xy() + door.facePlane.normal.xy() * 220;
    const auto headingError = [](Vec2f target) {
        const Vec2f delta = target - pParty->pos.xy();
        const int desired = TrigLUT.atan2(delta.x, delta.y);
        return ((desired - pParty->_viewYaw + 3072) & 2047) - 1024;
    };
    const auto tap = [&game](PlatformKey key) {
        game.pressKey(key);
        game.tick();
        game.releaseKey(key);
        game.tick();
    };
    for (int step = 0; step < 150 && (approach - pParty->pos.xy()).length() > 100; ++step) {
        const int error = headingError(approach);
        tap(std::abs(error) > 70 ? (error > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT) : PlatformKey::KEY_UP);
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
    }
    ASSERT_LT((approach - pParty->pos.xy()).length(), 100) << fmt::format("party=({},{}) approach=({},{})",
        pParty->pos.x, pParty->pos.y, approach.x, approach.y);
    for (int step = 0; step < 20 && std::abs(headingError(doorCenter.xy())) > 70; ++step)
        tap(headingError(doorCenter.xy()) > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE) << fmt::format("event={} party=({},{},{}) yaw={} status={}",
        door.eventId, pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, engine->_statusBar->get());
    ASSERT_NE(window_SpeakInHouse, nullptr);
    for (int step = 0; step < 3 && current_screen_type == SCREEN_HOUSE; ++step) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(window_SpeakInHouse, nullptr);
}

GAME_TEST(MM8Headless, SessionPreviewIsTitleLockedAndRequiresExplicitProfileSelection) {
    GameStarterOptions options;
    options.gameTitle = GameTitle::MM8;
    options.dataPath = Path("/synthetic-mm8");
    options.ramFsUserData = true;
    options.mm8SessionPreview = true;
    EXPECT_NO_THROW(validateGameStarterOptions(options)); // The owner's interactive helper.
    options.headless = true;
    EXPECT_NO_THROW(validateGameStarterOptions(options)); // The same helper's automated checks.

    for (GameTitle other : {GameTitle::MM6, GameTitle::MM7}) {
        options.gameTitle = other;
        EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "MM8 session preview requires");
    }
    options.gameTitle = GameTitle::MM8;
    options.userPath = Path("/synthetic-native-profile");
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "without a disk profile");
    options.ramFsUserData = false;
    EXPECT_NO_THROW(validateGameStarterOptions(options)); // Explicit disk profile, independently validated before initialization.
    options.userPath = Path();
    options.ramFsUserData = false;
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "RAM-only user data");
    options.ramFsUserData = true;
    options.dataPath = Path();
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "explicit MM8 data");
    options.dataPath = Path("/synthetic-mm8");
    options.mm8FoundationTest = true;
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "MM8 session preview requires");
    options.mm8FoundationTest = false;
    options.mm8SessionPreview = false;
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "runtime is not implemented yet");
}
