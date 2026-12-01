#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Objects/Character.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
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
    game.tick(2);
}

static void useEventFace(EngineController &game, int eventId) {
    // Stands the party in front of a side face that runs the event, facing it, and presses Space.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const std::vector<BLVFace> &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (size_t i = 0; i < faces.size(); i++) {
        const BLVFace &face = faces[i];
        if (face.eventId != eventId || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue; // The chest stands against a wall on this side.
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        return;
    }
    throw Exception("No face to stand in front of runs event {}", eventId);
}

static void travel(EngineController &game, int eventId) {
    // Uses the map exit that runs the event and confirms the trip.
    useEventFace(game, eventId);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    game.skipLoadingScreen();
    game.tick();
    if (current_screen_type == SCREEN_NPC_DIALOGUE) { // The Abandoned Temple's priest greets the party.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
}

GAME_TEST(MM8Saves, DungeonKeepsChestItems) {
    // Leaving an MM8 map threw in the autosave, which refused MM8's NPC table, so no door or exit worked. The items a
    // chest in the Abandoned Temple rolled when the party first walked in have to be there when the party comes back.
    createHero(game);
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");

    auto mapTape = tapes.map();
    auto chestTape = tapes.custom([=] {
        std::vector<int> items;
        if (engine->_currentLoadedMapId == temple && vChests.size() > 4)
            for (InventoryEntry entry : vChests[4].inventory.entries())
                items.push_back(std::to_underlying(entry->itemId));
        return items;
    });
    test.startTaping();

    travel(game, 501); // The temple entrance on Dagger Wound Island.
    travel(game, 501); // The temple's exit to the island.
    travel(game, 501);
    test.stopTaping();

    EXPECT_EQ(mapTape, tape(island, temple, island, temple));
    ASSERT_EQ(chestTape.size(), 5); // Nothing, the shipped chest, the rolled one, nothing on the island, back in the temple.
    EXPECT_EQ(chestTape[1].size(), 8);
    EXPECT_EQ(chestTape[2].size(), 24);
    EXPECT_EQ(chestTape[4], chestTape[2]);
}

GAME_TEST(MM8Saves, MainMenuLoadAndQuickLoadStayInThePreviewMenu) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(2);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick(2);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_TRUE(engine->_pendingLoadFileName.empty());
    EXPECT_TRUE(!ufs->exists("saves") || ufs->ls("saves").empty());
}

GAME_TEST(MM8Saves, PreviewRefusesPersistenceButKeepsTheLiveDungeonSession) {
    createHero(game);
    travel(game, 501);
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    ASSERT_GT(vChests.size(), 4);
    const auto chestItems = [] {
        std::vector<int> items;
        for (InventoryEntry entry : vChests[4].inventory.entries())
            items.push_back(std::to_underlying(entry->itemId));
        return items;
    };
    const std::vector<int> originalChest = chestItems();
    ASSERT_FALSE(originalChest.empty());
    ASSERT_TRUE(!ufs->exists("saves") || ufs->ls("saves").empty());

    game.runGameRoutine([&] {
        const Vec3f beforePosition = pParty->pos;
        const int beforeHealth = pParty->pCharacters[0].health;
        const int beforeMana = pParty->pCharacters[0].mana;
        const auto beforeGameState = uGameState;
        std::vector<std::pair<std::string, std::string>> beforeDeltas;
        for (const auto &[name, bytes] : pMapDeltas)
            beforeDeltas.emplace_back(name, bytes.str());
        std::ranges::sort(beforeDeltas);

        EXPECT_THROW_MESSAGE(createSaveData(false, "Preview"), "MM8 session preview cannot encode a save");
        EXPECT_TRUE(saveGame(false, false, "saves/preview.mm7", "Preview").locationName.empty());
        EXPECT_TRUE(saveGame(true, false, "saves/autosave.mm7").locationName.empty());
        doSavegame({}, "Preview");
        quickSaveGame();
        EXPECT_FALSE(loadGame("preview.mm7"));
        quickLoadGame();

        EXPECT_EQ(pParty->pos, beforePosition);
        EXPECT_EQ(pParty->pCharacters[0].health, beforeHealth);
        EXPECT_EQ(pParty->pCharacters[0].mana, beforeMana);
        EXPECT_EQ(uGameState, beforeGameState);
        EXPECT_EQ(engine->_currentLoadedMapId, temple);
        EXPECT_EQ(chestItems(), originalChest);
        std::vector<std::pair<std::string, std::string>> afterDeltas;
        for (const auto &[name, bytes] : pMapDeltas)
            afterDeltas.emplace_back(name, bytes.str());
        std::ranges::sort(afterDeltas);
        EXPECT_EQ(afterDeltas, beforeDeltas);
        EXPECT_TRUE(!ufs->exists("saves") || ufs->ls("saves").empty());
    });

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_EQ(engine->_statusBar->get(), "Saving is unavailable in the MM8 session preview.");
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_EQ(engine->_statusBar->get(), "Loading is unavailable in the MM8 session preview.");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_statusBar->get(), "Saving is unavailable in the MM8 session preview.");
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_statusBar->get(), "Loading is unavailable in the MM8 session preview.");
    EXPECT_EQ(chestItems(), originalChest);
    EXPECT_TRUE(!ufs->exists("saves") || ufs->ls("saves").empty());

    // Refusing persistence must not disable the native RAM-only map delta owner.
    travel(game, 501);
    travel(game, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    EXPECT_EQ(chestItems(), originalChest);
    EXPECT_TRUE(!ufs->exists("saves") || ufs->ls("saves").empty());
}

GAME_TEST(MM8Saves, OrdinaryFractionalMovementPreparesNativeCoordinatesWithoutChangingLiveState) {
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    auto fractional = [] {
        const Vec3f position = pParty->pos;
        return std::round(position.x) != position.x || std::round(position.y) != position.y || std::round(position.z) != position.z;
    };
    game.pressKey(PlatformKey::KEY_LEFT);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_LEFT);
    game.tick();
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 40; ++frame) {
        game.tick();
        if (fractional())
            break;
    }
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_TRUE(fractional()); // The input path must demonstrate a real source state the strict wire bridge refuses.
    const Vec3f position = pParty->pos;
    const Vec3f velocity = pParty->velocity;
    const int selection = pParty->activeCharacterIndex();
    const int random = grng->peek(1000000);
    const int visualRandom = vrng->peek(1000000);
    EXPECT_THROW(captureMM8PartyGlobals(*pParty), Exception);
    auto prepared = prepareMM8CaptureCoordinates(*pParty);
    const auto globals = captureMM8PartyGlobals(*prepared);
    // Synthetic backing for these two field groups only, not a native new-session factory.
    MM8PartyRecord record(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    replaceMM8PartyGlobals(globals, &record);
    captureMM8PartyContinuation(*prepared, record, &record);
    EXPECT_EQ(readMM8PartyGlobals(record).position, globals.position);
    const auto continuation = readMM8PartyContinuation(record);
    EXPECT_EQ(continuation.velocity, (std::array<int64_t, 3>{static_cast<int64_t>(prepared->velocity.x),
        static_cast<int64_t>(prepared->velocity.y), static_cast<int64_t>(prepared->velocity.z)}));
    EXPECT_EQ(prepared->pos, Vec3f(std::round(position.x), std::round(position.y), std::round(position.z)));
    EXPECT_EQ(prepared->velocity, Vec3f(std::trunc(velocity.x), std::trunc(velocity.y), std::trunc(velocity.z)));
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(pParty->velocity, velocity);
    EXPECT_EQ(pParty->activeCharacterIndex(), selection);
    EXPECT_EQ(grng->peek(1000000), random);
    EXPECT_EQ(vrng->peek(1000000), visualRandom);
}

GAME_TEST(MM8Saves, InputCreatedBeaconUsesNativeArchiveIdentityAndValidatedPreviewAfterCompaction) {
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    const std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t index : members)
        if (index != 0)
            pParty->pCharacters.rosterAt(index) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_LoadPlayerPortraitsAndVoices();
    Character &caster = pParty->pCharacters.rosterAt(28);
    caster.setSkillValue(SKILL_WATER, CombinedSkillValue(6, MASTERY_GRANDMASTER));
    caster.setSpellKnown(SPELL_WATER_LLOYDS_BEACON, true);
    caster.mana = 1000;
    caster.timeToRecovery = 0_ticks;
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_WATER_LLOYDS_BEACON), 4);
    game.tick(2); // Casting queues the book-open message for the next frame.
    game.pressGuiButton("LloydsBook_Slot4");
    game.tick();
    if (current_screen_type != SCREEN_GAME) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_TRUE(caster.vBeacons[4].has_value());
    ASSERT_NE(caster.vBeacons[4]->image, nullptr);
    EXPECT_EQ(caster.vBeacons[4]->image->size(), Sizei(92, 68));
    EXPECT_NO_THROW(makeMM8CharacterPresentationContext(GameTitle::MM8, *pPortraitFrameTable));
    LodReader games(dfs->read("data/games.lod"));
    const auto context = makeMM8BeaconContext(GameTitle::MM8, games, *pMapTable);
    const auto nativeMap = context.runtimeMap(engine->_currentLoadedMapId);
    EXPECT_TRUE(ascii::noCaseEquals(games.entryNameAtDirectoryIndex(nativeMap.nativeIndex + 1), nativeMap.filename));
    games.close();
    auto prepared = prepareMM8CaptureCoordinates(*pParty);
    MM8CharacterRecord record;
    MM8BeaconPreviews previews;
    previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    previews.characterIdentity = "mm8:roster-28";
    previews.images[4] = caster.vBeacons[4]->image;
    captureMM8CharacterBeacons(prepared->pCharacters.rosterAt(28), record, context, previews, &record);
    EXPECT_EQ(readMM8CharacterBeacons(record).beacons[4].mapIndex, nativeMap.nativeIndex);
    Character restored;
    applyMM8CharacterBeacons(record, context, previews, &restored);
    ASSERT_TRUE(restored.vBeacons[4].has_value());
    EXPECT_EQ(restored.vBeacons[4]->mapId, engine->_currentLoadedMapId);
    EXPECT_EQ(restored.vBeacons[4]->image, caster.vBeacons[4]->image);
    EXPECT_EQ(restored.vBeacons[4]->_partyPos, prepared->pCharacters.rosterAt(28).vBeacons[4]->_partyPos);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 3>{49, 7, 28});
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(2), 28u);
    EXPECT_EQ(pParty->pCharacters[2].vBeacons[4]->image, previews.images[4]);
}

GAME_TEST(MM8Saves, NativeHazardTimerUsesWaterAndLavaCadenceAndStrictExpiry) {
    createHero(game);
    game.runGameRoutine([&] {
        const Time now = pParty->GetPlayingTime();
        pParty->uFlags = PARTY_FLAG_WATER_DAMAGE;
        pParty->_6FC_water_lava_timer = now - 1_ticks;
        _494035_timed_effects__water_walking_damage__etc(0_ticks);
        EXPECT_EQ(pParty->_6FC_water_lava_timer, now + 64_ticks);
        pParty->_6FC_water_lava_timer = now;
        const int health = pParty->pCharacters[0].health;
        _494035_timed_effects__water_walking_damage__etc(0_ticks);
        EXPECT_EQ(pParty->_6FC_water_lava_timer, now);
        EXPECT_EQ(pParty->pCharacters[0].health, health);
        pParty->uFlags = PARTY_FLAG_BURNING;
        pParty->_6FC_water_lava_timer = now - 1_ticks;
        _494035_timed_effects__water_walking_damage__etc(0_ticks);
        EXPECT_EQ(pParty->_6FC_water_lava_timer, now + 128_ticks);
    });
}

GAME_TEST(MM8Saves, NativeTalkingPresentationRestoresExactStateWithoutRandomDraws) {
    createHero(game);
    const auto context = makeMM8CharacterPresentationContext(GameTitle::MM8, *pPortraitFrameTable);
    Character &hero = pParty->pCharacters[0];
    game.runGameRoutine([&] {
        hero.playEmotion(PORTRAIT_TALK, 512_ticks);
        hero.talkAnimation.update(1_ticks);
        const auto before = hero.talkAnimation.captureState();
        const int gameplayRandom = grng->peek(1000000);
        const int visualRandom = vrng->peek(1000000);
        const auto fields = captureMM8CharacterPresentation(hero, context);
        MM8CharacterRecord record;
        replaceMM8CharacterPresentation(fields, &record);
        Character restored;
        applyMM8CharacterPresentation(readMM8CharacterPresentation(record), context, &restored);
        EXPECT_EQ(restored.portrait, hero.portrait);
        EXPECT_EQ(restored.portraitTimePassed, hero.portraitTimePassed);
        EXPECT_EQ(restored.portraitTimeLength, hero.portraitTimeLength);
        EXPECT_EQ(restored.talkAnimation.captureState().portrait, before.portrait);
        EXPECT_EQ(restored.talkAnimation.captureState().elapsed, before.elapsed);
        EXPECT_EQ(restored.talkAnimation.currentFrameIndex(), hero.talkAnimation.currentFrameIndex());
        EXPECT_EQ(grng->peek(1000000), gameplayRandom);
        EXPECT_EQ(vrng->peek(1000000), visualRandom);
    });
}
