#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <functional>
#include <numbers>
#include <optional>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8FreshPartyCapture.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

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
    auto chestWireTape = tapes.custom([temple] {
        if (engine->_currentLoadedMapId != temple || vChests.size() <= 4)
            return std::string();
        for (InventoryEntry entry : vChests[4].inventory.entries())
            if (isRandomItem(entry->itemId))
                return std::string(); // Observe complete generated chests, not the transient authored markers.
        // Explicit MM8 owner codec: all 140 native 36-byte records, matrix words, type and flags.
        // No chest open/pick/disarm occurs, so every byte must survive the ordinary map round trip.
        Chest_MM7 wire{};
        captureMM8Chest(vChests[4], mm8::liveInventoryContext(), &wire);
        return std::string(reinterpret_cast<const char *>(&wire), sizeof(wire));
    });
    test.startTaping();

    travel(game, 501); // The temple entrance on Dagger Wound Island.
    travel(game, 501); // The temple's exit to the island.
    travel(game, 501);
    test.stopTaping();

    EXPECT_EQ(mapTape, tape(island, temple, island, temple));
    ASSERT_EQ(chestTape.size(), 5); // Nothing, the shipped chest, the rolled one, nothing on the island, back in the temple.
    EXPECT_EQ(chestTape[1].size(), 8);
    // Marker count and empty/gold/item choices depend on prior creation/roster generation. This save control
    // requires completed positive generation and exact conservation, independently of that random cardinality.
    ASSERT_FALSE(chestTape[2].empty());
    for (int id : chestTape[2]) {
        EXPECT_GT(id, 0);
        EXPECT_LE(id, 802);
        EXPECT_FALSE(isRandomItem(static_cast<ItemId>(id)));
    }
    EXPECT_EQ(chestTape[4], chestTape[2]);
    ASSERT_EQ(chestWireTape.size(), 4); // Absent, first complete generation, absent on island, returned chest.
    EXPECT_TRUE(chestWireTape[0].empty());
    ASSERT_EQ(chestWireTape[1].size(), sizeof(Chest_MM7));
    EXPECT_TRUE(chestWireTape[2].empty());
    EXPECT_EQ(chestWireTape[3], chestWireTape[1]);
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

GAME_TEST(MM8Saves, ActualNewGameCapturesAllFiftyRecordsFromItsInitializationReceipt) {
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto receipt = retainMM8NewSessionBacking(*pParty);
    EXPECT_EQ(receipt.activeRosterIndexes(), std::vector<int>({0}));
    const Vec3f position = pParty->pos;
    const Vec3f velocity = pParty->velocity;
    const int selection = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
    const int random = grng->peek(1000000);
    const int visualRandom = vrng->peek(1000000);
    LodReader games(dfs->read("data/games.lod"));
    const auto maps = makeMM8BeaconContext(GameTitle::MM8, games, *pMapTable);
    const auto presentation = makeMM8CharacterPresentationContext(GameTitle::MM8, *pPortraitFrameTable);
    const auto inventory = mm8::liveInventoryContext();
    const auto captured = captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps);
    EXPECT_TRUE(captured.beaconImages.empty());
    EXPECT_EQ(captured.party.activeRosterIndexes(), std::vector<int>({0}));
    std::array<MM8BeaconPreviews, 50> previews;
    for (int roster = 0; roster < 50; ++roster) {
        const auto record = captured.party.character(roster);
        const Character &source = pParty->pCharacters.rosterAt(roster);
        EXPECT_EQ(record.name(), source.name);
        EXPECT_EQ(record.health(), source.health);
        EXPECT_EQ(record.mana(), source.mana);
        previews[roster].policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        previews[roster].characterIdentity = "mm8:roster-" + std::to_string(roster);
        for (int index = 0; index < source.inventory.capacity(); ++index)
            if (!source.inventory.entry(index))
                EXPECT_TRUE(source.inventory.vacantItem(index).mm8RawRecord.has_value());
    }
    MM8PartyFieldProjection restored(captured.party, mm8::portraitRules(), inventory, presentation, maps, previews);
    const auto recaptured = restored.capture();
    EXPECT_TRUE(std::ranges::equal(recaptured.bytes(), captured.party.bytes()));
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(pParty->velocity, velocity);
    EXPECT_EQ(pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1, selection);
    EXPECT_EQ(grng->peek(1000000), random);
    EXPECT_EQ(vrng->peek(1000000), visualRandom);
    const std::string original(reinterpret_cast<const char *>(receipt.bytes().data()), receipt.bytes().size());
    pParty->pCharacters.rosterAt(49).architectAlchemyTraining = true;
    const auto withTraining = captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps);
    const auto trained = std::ranges::find(withTraining.fork.characters, "mm8:roster-49", &MM8ForkCharacterState::instanceId);
    ASSERT_NE(trained, withTraining.fork.characters.end());
    EXPECT_TRUE(trained->architectAlchemyTraining);
    pParty->pCharacters.rosterAt(49).sResPhysicalBase = 1;
    EXPECT_THROW(captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps), Exception);
    pParty->pCharacters.rosterAt(49).sResPhysicalBase = 0;
    const auto retained = retainMM8NewSessionBacking(*pParty);
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(retained.bytes().data()), retained.bytes().size()), original);
    pParty->pCharacters.rosterAt(49).architectAlchemyTraining = false;
    pParty->artifactCollectionVersion = 1;
    EXPECT_THROW(captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps), Exception);
    pParty->artifactCollectionVersion = 0;
    pParty->isArtifactCollected[pParty->isArtifactCollected.indices().front()] = true;
    EXPECT_THROW(captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps), Exception);
    pParty->isArtifactCollected.fill(false);
    LloydBeacon late;
    late.uBeaconTime = Time::fromTicks(100);
    late._partyPos = {1.75f, -2.5f, 4.25f};
    late.mapId = engine->_currentLoadedMapId;
    auto &slot = pParty->pCharacters.rosterAt(49).vBeacons[4];
    slot = late;
    EXPECT_THROW(captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps), Exception);
    EXPECT_EQ(grng->peek(1000000), random);
    EXPECT_EQ(vrng->peek(1000000), visualRandom);
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(slot->_partyPos, late._partyPos);
    const auto afterFailure = retainMM8NewSessionBacking(*pParty);
    EXPECT_TRUE(std::ranges::equal(afterFailure.bytes(), receipt.bytes()));
    slot->image = GraphicsImage::Create(RgbaImage::solid(Color(20, 40, 60), 92, 68));
    const auto withBeacon = captureMM8FreshParty(*pParty, mm8::portraitRules(), inventory, presentation, maps);
    ASSERT_EQ(withBeacon.beaconImages.size(), 1);
    EXPECT_EQ(withBeacon.beaconImages.front().name, "lloyd494.pcx");
    EXPECT_EQ(slot->_partyPos, late._partyPos);
    slot.reset();
}

GAME_TEST(MM8Saves, ActualNewGameBuildsAndInspectsCompleteDetachedSessionPacket) {
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    LodReader games(dfs->read("data/games.lod"));
    const auto maps = makeMM8BeaconContext(GameTitle::MM8, games, *pMapTable);
    const auto presentation = makeMM8CharacterPresentationContext(GameTitle::MM8, *pPortraitFrameTable);
    const auto inventory = mm8::liveInventoryContext();
    const auto npcs = makeMM8NpcContext(GameTitle::MM8, *pNPCStats);
    const MM8OverlayContext overlayContext(GameTitle::MM8, pOverlayTable->overlays.size());
    const auto sizes = mm8::nativeChestSizes();
    const auto entities = makeMM8MapEntityContext(GameTitle::MM8, *pMonsterStats, *pMonsterList, *pObjectTable,
                                                  *pSpriteFrameTable, *pSpellStats, *pHostilityTable, pNPCStats->pNPCData.size());
    const MM8SessionResources resources{mm8::portraitRules(), inventory, presentation, maps, npcs, overlayContext,
                                       games, {}, std::vector<Sizei>(sizes.begin(), sizes.end()), &entities};
    mm8::recordArcomageGameResult(static_cast<HouseId>(mm8::kFirstArcomageTavern), true);
    mm8::recordArcomageGameResult(static_cast<HouseId>(mm8::kFirstArcomageTavern), false);
    EXPECT_EQ(pParty->uNumArcomageWins, 1);
    EXPECT_EQ(pParty->uNumArcomageLoses, 1);
    const auto randomComponent = application->component<EngineRandomComponent>();
    const auto rng = randomComponent->captureGameplayState();
    const int visualRandom = vrng->peek(1000000);
    const Vec3f position = pParty->pos;
    const Time visitTime = pOutdoor->lastVisitTime;
    const auto oldCurrent = Blob::share(pMapDeltas.at("out01.ddm"));
    const size_t opaqueSlot = pSpriteObjects.size();
    SpriteObject opaque;
    opaque.uSpellID = static_cast<SpellId>(MM8_OPAQUE_SPRITE_SPELL_ID);
    opaque.mm8OpaqueSpellId = 108; // An unused native racial slot, not semantic Darkfire108.
    opaque.containing_item.mm8RawRecord.emplace();
    pSpriteObjects.push_back(opaque);
    SpriteObject removedKnown;
    removedKnown.uSpellID = SPELL_MIND_MIND_BLAST;
    removedKnown.containing_item.mm8RawRecord.emplace();
    pSpriteObjects.push_back(removedKnown);
    const auto deltas = captureMM8MapDeltas(pParty->playing_time);
    EXPECT_EQ(pOutdoor->lastVisitTime, visitTime);
    EXPECT_EQ(pMapDeltas.at("out01.ddm").str(), oldCurrent.str());
    const auto &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    auto dates = snapshotMM8DateSchedule();
    // Synthetic bank: the shipped campaign does not register date triggers.
    dates.count = 2;
    dates.records[0].id = 0x3D01;
    dates.records[0].yearPlusOne = 0;
    dates.records[0].enabled = 1;
    dates.records[0].eventId = 60000;
    dates.records[0].triggerStep = 0;
    dates.records[1].lastFiringTicks = -777; // Disabled metadata stays opaque.
    dates.records[1].eventId = UINT32_MAX;
    dates.records[9].padding = {0x81, 0x7D};
    const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, deltas,
                                      engine->_globalEventMap, engine->_localEventMap, mapName, "MM8 packet control", dates};
    const auto staleDeltas = captureMM8MapDeltas(pParty->playing_time - Duration::fromTicks(1));
    const MM8FreshSessionSource staleSource{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, staleDeltas,
                                           engine->_globalEventMap, engine->_localEventMap, mapName, "MM8 packet control", dates};
    EXPECT_THROW(captureMM8FreshSession(staleSource, resources), Exception);
    auto foreignNpcs = std::make_unique<NPCStats>(*pNPCStats);
    foreignNpcs->pOriginalNPCData.back().name += " foreign";
    foreignNpcs->pNPCData.back().name = foreignNpcs->pOriginalNPCData.back().name;
    const MM8FreshSessionSource foreignSource{*pParty, *gameTimer, *pActiveOverlayList, *foreignNpcs, rng, deltas,
                                             engine->_globalEventMap, engine->_localEventMap, mapName, "MM8 packet control", dates};
    EXPECT_THROW(captureMM8FreshSession(foreignSource, resources), Exception);
    EvtProgram dateEvents;
    EvtInstruction date;
    date.opcode = EVENT_EnableDateTimer;
    dateEvents.add(1, date);
    const MM8FreshSessionSource dateSource{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, deltas,
                                          engine->_globalEventMap, dateEvents, mapName, "MM8 packet control", dates};
    EXPECT_NO_THROW(captureMM8FreshSession(dateSource, resources));
    const auto savedTime = pParty->playing_time;
    constexpr int64_t maximumDateTicks = ((int64_t{INT32_MAX} + 1) * 128 - 1) / 30;
    pParty->playing_time = Time::fromTicks(maximumDateTicks + 1);
    const auto futureMaps = captureMM8MapDeltas(pParty->playing_time);
    const MM8FreshSessionSource futureSource{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, futureMaps,
        engine->_globalEventMap, engine->_localEventMap, mapName, "Out-of-range date clock", dates};
    EXPECT_THROW(captureMM8FreshSession(futureSource, resources), Exception);
    pParty->playing_time = savedTime;
    auto packet = captureMM8FreshSession(source, resources);
    EXPECT_EQ(packet.entries().size(), deltas.size() + 10); // Image-free legacy packets remain valid.
    const Blob preview = encodeMM8SaveThumbnail(RgbaImage::solid(Color(19, 37, 71), 260, 160));
    auto previewSource = source;
    previewSource.thumbnailPcx = &preview;
    auto previewPacket = captureMM8FreshSession(previewSource, resources);
    EXPECT_EQ(previewPacket.entries().size(), packet.entries().size() + 1);
    EXPECT_EQ(previewPacket.read(MM8_SAVE_THUMBNAIL_ENTRY).str(), preview.str());
    const Blob malformedPreview = Blob::fromString("bad optional image");
    previewSource.thumbnailPcx = &malformedPreview;
    EXPECT_THROW(captureMM8FreshSession(previewSource, resources), Exception);
    packet.upsert("future.bin", Blob::fromString("opaque extension retained"));
    packet.upsert("lloyd494.pcx", Blob::fromString("dormant native preview"));
    Blob packetBytes;
    serialize(packet, &packetBytes);
    const MM8StagedSession loaded(packetBytes, resources);
    const auto originalFork = packet.read(MM8_FORK_STATE_ENTRY);
    const auto originalSchema = packet.read(MM8_SESSION_SCHEMA_ENTRY);
    packet.removeOwnedOptional(MM8_FORK_STATE_ENTRY);
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.removeOwnedOptional(MM8_SESSION_SCHEMA_ENTRY);
    EXPECT_NO_THROW(inspectMM8SessionPacket(packet, resources)); // Only old-port packets with neither owner default neutral.
    packet.upsert(std::string(MM8_SESSION_SCHEMA_ENTRY), Blob::share(originalSchema));
    std::string invalidFork(originalFork.str());
    invalidFork[12] = 8; // A future party flag must never be silently discarded.
    packet.upsert(std::string(MM8_FORK_STATE_ENTRY), Blob::fromString(invalidFork));
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.replace(MM8_FORK_STATE_ENTRY, Blob::share(originalFork));
    EXPECT_FALSE(loaded.indoors());
    ASSERT_NE(loaded.outdoorBase(), nullptr);
    ASSERT_NE(loaded.outdoorDelta(), nullptr);
    ASSERT_EQ(loaded.outdoorDelta()->spriteObjects.size(), pSpriteObjects.size());
    ASSERT_EQ(loaded.outdoorDelta()->opaqueSpriteSpellIds.size(), pSpriteObjects.size());
    EXPECT_EQ(loaded.outdoorDelta()->opaqueSpriteSpellIds[opaqueSlot], 108);
    EXPECT_EQ(loaded.outdoorDelta()->spriteObjects[opaqueSlot].uSpellID, MM8_OPAQUE_SPRITE_SPELL_ID);
    EXPECT_EQ(loaded.outdoorDelta()->spriteObjects[opaqueSlot + 1].uSpellID, std::to_underlying(SPELL_MIND_MIND_BLAST));
    EXPECT_EQ(loaded.indoorBase(), nullptr);
    EXPECT_EQ(loaded.mapDeltas().size(), deltas.size());
    EXPECT_EQ(loaded.npcs().records.size(), MM8NpcBacking::npcCount);
    EXPECT_TRUE(loaded.clock().isPaused());
    EXPECT_EQ(loaded.clock().time(), gameTimer->time());
    EXPECT_EQ(loaded.rng(), rng);
    EXPECT_EQ(loaded.dates(), dates);
    EXPECT_EQ(loaded.party().uNumArcomageWins, pParty->uNumArcomageWins);
    EXPECT_EQ(loaded.party().uNumArcomageLoses, pParty->uNumArcomageLoses);
    Blob retainedPacket;
    serialize(loaded.originalPacket(), &retainedPacket);
    EXPECT_EQ(retainedPacket.str(), packetBytes.str());
    EXPECT_EQ(loaded.originalPacket().read("future.bin").str(), "opaque extension retained");
    const Blob originalParty = packet.read("party.bin");
    MM8PartyRecord uncovered(originalParty);
    auto last = uncovered.character(49);
    std::string lastBytes(reinterpret_cast<const char *>(last.bytes().data()), last.bytes().size());
    lastBytes[0x1D26] = 1;
    uncovered.replaceCharacter(49, Blob::fromString(std::move(lastBytes)));
    Blob badParty;
    serialize(uncovered, &badParty);
    packet.replace("party.bin", std::move(badParty));
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.replace("party.bin", Blob::share(originalParty));
    const Blob originalNpcs = packet.read("npcdata.bin");
    std::string badNpcs(originalNpcs.str());
    badNpcs[550 * MM8NpcBacking::npcStride] = 1; // Unowned native pointer is never a new-game pointer seed.
    packet.replace("npcdata.bin", Blob::fromString(std::move(badNpcs)));
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.replace("npcdata.bin", Blob::share(originalNpcs));
    EXPECT_EQ(loaded.originalPacket().read("npcdata.bin").str(), originalNpcs.str());
    MM8SessionHeader header;
    deserialize(packet.read("header.bin"), &header);
    EXPECT_EQ(header.mapName(), mapName);
    EXPECT_EQ(header.playingTimeTicks(), pParty->playing_time.ticks());
    GameplayRandomState restoredRng;
    decodeMM8SessionRng(packet.read(MM8_SESSION_RNG_ENTRY), GameTitle::MM8, &restoredRng);
    EXPECT_EQ(restoredRng, rng);
    EXPECT_EQ(randomComponent->captureGameplayState(), rng);
    EXPECT_EQ(vrng->peek(1000000), visualRandom);
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(pOutdoor->lastVisitTime, visitTime);
    const Blob originalHeader = packet.read("header.bin");
    header.setPlayingTimeTicks(header.playingTimeTicks() + 1);
    Blob edited;
    serialize(header, &edited);
    packet.replace("header.bin", std::move(edited));
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.replace("header.bin", Blob::share(originalHeader));
    const Blob originalMap = packet.read("out01.ddm");
    packet.replace("out01.ddm", Blob::fromString("broken native map"));
    EXPECT_THROW(inspectMM8SessionPacket(packet, resources), Exception);
    packet.replace("out01.ddm", Blob::share(originalMap));
    EXPECT_NO_THROW(inspectMM8SessionPacket(packet, resources));
    pNPCStats->pAdditionalNPC.back().rep = 1;
    EXPECT_THROW(captureMM8FreshSession(source, resources), Exception);
    pNPCStats->pAdditionalNPC.back().rep = 0;
    EXPECT_EQ(randomComponent->captureGameplayState(), rng);
    const MM8PartyRecord importedParty(loaded.originalPacket().read("party.bin"));
    beginMM8ImportedSessionBacking(*pParty, importedParty);
    EXPECT_THROW(captureMM8RetainedSession(source, resources, loaded.originalPacket()), Exception);
    beginMM8ImportedSessionBacking(*pParty, loaded);
    Blob foreignPacketBytes;
    serialize(loaded.originalPacket(), &foreignPacketBytes);
    MM8SaveEnvelope foreignPacket;
    deserialize(foreignPacketBytes, &foreignPacket);
    foreignPacket.upsert("future.bin", Blob::fromString("unrelated packet same Party"));
    EXPECT_THROW(captureMM8RetainedSession(source, resources, foreignPacket), Exception);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    EXPECT_THROW(captureMM8FreshSession(source, resources), Exception);
    const int priorGold = pParty->uNumGold;
    pParty->uNumGold += 123;
    dates.records[0].lastFiringTicks = 1234;
    dates.records[9].padding = {3, 7};
    previewSource.thumbnailPcx = &preview;
    const auto retainedPreview = captureMM8RetainedSession(previewSource, resources, loaded.originalPacket());
    Blob retainedPreviewBytes;
    serialize(retainedPreview, &retainedPreviewBytes);
    const MM8StagedSession pictured(retainedPreviewBytes, resources);
    beginMM8ImportedSessionBacking(*pParty, pictured);
    const auto preservedPreview = captureMM8RetainedSession(source, resources, pictured.originalPacket());
    EXPECT_EQ(preservedPreview.read(MM8_SAVE_THUMBNAIL_ENTRY).str(), preview.str());
    const Blob replacementPreview = encodeMM8SaveThumbnail(RgbaImage::solid(Color(83, 173, 241), 260, 160));
    previewSource.thumbnailPcx = &replacementPreview;
    const auto refreshedPreview = captureMM8RetainedSession(previewSource, resources, pictured.originalPacket());
    EXPECT_EQ(refreshedPreview.read(MM8_SAVE_THUMBNAIL_ENTRY).str(), replacementPreview.str());
    EXPECT_EQ(pictured.originalPacket().read(MM8_SAVE_THUMBNAIL_ENTRY).str(), preview.str());
    EXPECT_EQ(refreshedPreview.read("party.bin").str(), retainedPreview.read("party.bin").str());
    EXPECT_EQ(refreshedPreview.read("future.bin").str(), "opaque extension retained");
    previewSource.thumbnailPcx = &malformedPreview;
    EXPECT_THROW(captureMM8RetainedSession(previewSource, resources, pictured.originalPacket()), Exception);
    beginMM8ImportedSessionBacking(*pParty, loaded);
    const auto recaptured = captureMM8RetainedSession(source, resources, loaded.originalPacket());
    Blob recapturedBytes;
    serialize(recaptured, &recapturedBytes);
    const MM8StagedSession second(recapturedBytes, resources);
    EXPECT_EQ(second.party().uNumGold, priorGold + 123);
    EXPECT_EQ(second.rng(), rng);
    EXPECT_EQ(second.dates(), dates);
    EXPECT_NE(loaded.dates(), dates);
    EXPECT_EQ(second.outdoorDelta()->opaqueSpriteSpellIds[opaqueSlot], 108);
    EXPECT_EQ(second.originalPacket().read("future.bin").str(), "opaque extension retained");
    EXPECT_THROW(second.originalPacket().read("lloyd494.pcx"), Exception);
    EXPECT_EQ(loaded.originalPacket().read("lloyd494.pcx").str(), "dormant native preview");
    EXPECT_EQ(loaded.party().uNumGold, priorGold);
    EXPECT_EQ(randomComponent->captureGameplayState(), rng);
    const auto originalReceipt = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(originalReceipt);
    requireMM8ImportedSessionPacket(*pParty, *originalReceipt);
    {
        MM8SessionBackingCommit uncommitted(*pParty, second);
        requireMM8ImportedSessionPacket(*pParty, loaded.originalPacket());
    }
    requireMM8ImportedSessionPacket(*pParty, loaded.originalPacket()); // A failed write cannot advance the receipt.
    MM8SessionBackingCommit replaced(*pParty, second);
    beginMM8ImportedSessionBacking(*pParty, loaded);
    EXPECT_FALSE(replaced.commit()); // Reset/replacement while prepared invalidates the proposal.
    MM8SessionBackingCommit committed(*pParty, second);
    EXPECT_TRUE(committed.commit());
    EXPECT_FALSE(committed.commit());
    const auto committedReceipt = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(committedReceipt);
    EXPECT_EQ(committedReceipt->read("future.bin").str(), "opaque extension retained");
    requireMM8ImportedSessionPacket(*pParty, second.originalPacket());
    EXPECT_THROW(requireMM8ImportedSessionPacket(*pParty, loaded.originalPacket()), Exception);
}

GAME_TEST(MM8Saves, FullResetClearsDiscardedNativeItemsWithoutReleasingOldBuffOverlays) {
    createHero(game);
    const ActiveOverlayList originalOverlays = *pActiveOverlayList;
    pActiveOverlayList->pOverlays[49].animLength = 17;
    pActiveOverlayList->pOverlays[49].mm8OpaqueWord = 0x1234;
    pActiveOverlayList->mm8OpaqueTail = 71;
    pActiveOverlayList->mm8Redraw = 93;
    auto &hero = pParty->pCharacters.rosterAt(0);
    hero.pCharacterBuffs[CHARACTER_BUFF_BLESS].overlayId = 50;
    hero.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime = Time::fromTicks(100);
    pParty->pPartyBuffs[PARTY_BUFF_HASTE].overlayId = 50;
    pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime = Time::fromTicks(100);
    auto dirty = [](Item *item) {
        item->mm8RawRecord.emplace();
        item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 255);
        item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 77);
        item->maxCharges = 256; // Discarded invalid state must not pass through ordinary MM8 Item::Reset.
    };
    dirty(&pParty->pPickedItem);
    dirty(&pParty->standartItemsInShops[HOUSE_FIRST_SHOP][0]);
    dirty(&pParty->specialItemsInShops[HOUSE_LAST_SHOP][11]);
    dirty(&pParty->spellBooksInGuilds[HOUSE_LAST_MAGIC_GUILD][11]);
    dirty(&pParty->mm8SpellBooksInGuilds.back()[11][11]);
    EXPECT_NO_THROW(pParty->Reset());
    EXPECT_EQ(pActiveOverlayList->pOverlays[49].animLength, 17);
    EXPECT_EQ(pActiveOverlayList->pOverlays[49].mm8OpaqueWord, 0x1234);
    EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 71);
    EXPECT_EQ(pActiveOverlayList->mm8Redraw, 93);
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_HASTE].overlayId, 0);
    auto clean = [](const Item &item) {
        EXPECT_EQ(item.itemId, ITEM_NULL);
        EXPECT_EQ(item.maxCharges, 0);
        ASSERT_TRUE(item.mm8RawRecord);
        EXPECT_TRUE(std::ranges::all_of(item.mm8RawRecord->bytes(), [](std::byte b) { return b == std::byte(); }));
    };
    clean(pParty->pPickedItem);
    clean(pParty->standartItemsInShops[HOUSE_FIRST_SHOP][0]);
    clean(pParty->specialItemsInShops[HOUSE_LAST_SHOP][11]);
    clean(pParty->spellBooksInGuilds[HOUSE_LAST_MAGIC_GUILD][11]);
    clean(pParty->mm8SpellBooksInGuilds.back()[11][11]);
    for (const Character &character : pParty->pCharacters.roster()) {
        EXPECT_EQ(character.pCharacterBuffs[CHARACTER_BUFF_BLESS].overlayId, 0);
        for (int index = 0; index < character.inventory.capacity(); ++index)
            if (!character.inventory.entry(index))
                clean(character.inventory.vacantItem(index));
    }
    *pActiveOverlayList = originalOverlays;
}

GAME_TEST(MM8Saves, NativeMapRowsDoNotInheritLegacyMapSpecificFixes) {
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    const MapId indoor = pMapTable->GetMapInfo("d05.blv");
    game.runGameRoutine([indoor] {
        engine->_pendingTransition = MapDestination(indoor, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
    });
    game.tick();
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, indoor);
    // Reuse a fully supported owned MM8 indoor map under each colliding ordinal. This isolates dispatch
    // from unrelated later-map event semantics while executing complete preparation through the normal loop.
    const MapData firstMap = pMapTable->pInfos[indoor];
    ASSERT_FALSE(pActors.empty());
    ScopedRollback<uint16_t> radius(&pMonsterList->monsters[pActors.front().monsterInfo.id].monsterRadius, 200);
    for (MapId alias : {MAP_BREEDING_ZONE, MAP_WALLS_OF_MIST, MAP_LINCOLN, MAP_TEMPLE_OF_BAA}) {
        SCOPED_TRACE(std::to_underlying(alias));
        ScopedRollback<MapData> row(&pMapTable->pInfos[alias], firstMap);
        ScopedRollback<MapId> currentId(&engine->_currentLoadedMapId, indoor);
        game.runGameRoutine([&] {
            ASSERT_FALSE(pActors.empty());
            pActors.front().monsterInfo.exp = 12345;
            pActors.front().monsterInfo.goldDiceRolls = 7;
            pActors.front().monsterInfo.treasureType = RANDOM_ITEM_SWORD;
            pActors.front().monsterInfo.spell2Id = SPELL_SPIRIT_SPIRIT_LASH;
            engine->_persistentVariables.mapVars[15] = 0;
            engine->_persistentVariables.mapVars[16] = 0;
            engine->_persistentVariables.mapVars[17] = 0;
            engine->_persistentVariables.mapVars[18] = 99;
            autoSave(); // Normal transitions park the departing MM8 map before requesting preparation.
            engine->_pendingTransition = MapDestination(alias, MAP_START_POINT_PARTY);
            engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
            uGameState = GAME_STATE_CHANGE_LOCATION;
            onMapLeave();
        });
        game.tick();
        game.skipLoadingScreen();
        ASSERT_EQ(engine->_currentLoadedMapId, alias);
        ASSERT_FALSE(pActors.empty());
        EXPECT_EQ(pActors.front().monsterInfo.exp, 12345);
        EXPECT_EQ(pActors.front().monsterInfo.goldDiceRolls, 7);
        EXPECT_EQ(pActors.front().monsterInfo.treasureType, RANDOM_ITEM_SWORD);
        EXPECT_EQ(pActors.front().radius, 200);
        EXPECT_EQ(pActors.front().monsterInfo.spell2Id, SPELL_SPIRIT_SPIRIT_LASH);
        EXPECT_EQ(engine->_persistentVariables.mapVars[18], 99);
    }
}

static void withMM8RestoreResources(const std::function<void(const MM8SessionResources &)> &use) {
    LodReader games(dfs->read("data/games.lod"));
    const auto maps = makeMM8BeaconContext(GameTitle::MM8, games, *pMapTable);
    const auto presentation = makeMM8CharacterPresentationContext(GameTitle::MM8, *pPortraitFrameTable);
    const auto inventory = mm8::liveInventoryContext();
    const auto npcs = makeMM8NpcContext(GameTitle::MM8, *pNPCStats);
    const MM8OverlayContext overlays(GameTitle::MM8, pOverlayTable->overlays.size());
    const auto sizes = mm8::nativeChestSizes();
    const auto entities = makeMM8MapEntityContext(GameTitle::MM8, *pMonsterStats, *pMonsterList, *pObjectTable,
                                                 *pSpriteFrameTable, *pSpellStats, *pHostilityTable, pNPCStats->pNPCData.size());
    const MM8SessionResources resources{mm8::portraitRules(), inventory, presentation, maps, npcs, overlays,
                                       games, {}, std::vector<Sizei>(sizes.begin(), sizes.end()), &entities};
    use(resources);
}

GAME_TEST(MM8Saves, RestoredWorldPreservesSavedOwnersWithoutGeneration) {
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    if (std::getenv("ENROTH_MM8_RESTORE_INDOOR")) {
        const MapId indoor = pMapTable->GetMapInfo("d05.blv");
        game.runGameRoutine([indoor] {
            engine->_pendingTransition = MapDestination(indoor, MAP_START_POINT_PARTY);
            engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
            uGameState = GAME_STATE_CHANGE_LOCATION;
            onMapLeave();
        });
        game.tick();
        game.skipLoadingScreen();
        ASSERT_EQ(engine->_currentLoadedMapId, indoor);
    }
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        withMM8RestoreResources([&](const MM8SessionResources &resources) {
            ASSERT_FALSE(pActors.empty());
            for (size_t board = 0; board < pParty->mm8BountyBoards.size(); ++board)
                pParty->mm8BountyBoards[board] = {Time::fromTicks(1000 + board), pActors[0].monsterInfo.id, false};
            Actor::Die(0);
            for (const auto &board : pParty->mm8BountyBoards)
                EXPECT_TRUE(board.killed);
            pActors[0].radius = 91;
            pActors[0].moveSpeed = 86;
            pParty->arenaState = ARENA_STATE_FIGHTING;
            pParty->arenaLevel = ARENA_LEVEL_LORD;
            pParty->uNumArenaWins[ARENA_LEVEL_LORD] = 17;
            pParty->armageddon_timer = 256_ticks;
            pParty->armageddonDamage = 7;
            pParty->armageddonForceCount = 60;
            pParty->pCharacters.rosterAt(49).architectAlchemyTraining = true;
            setEvtVariable(pParty->pCharacters[0], VAR_MagicResistance, 73);
            setEvtVariable(pParty->pCharacters[0], VAR_LightResistance, 74);
            setEvtVariable(pParty->pCharacters[0], VAR_DarkResistanceBonus, 75);
            Item ring;
            mm8::setItemIdIntoNull(&ring, ITEM_MM8_WARLORDS_RING, std::to_underlying(ITEM_IDENTIFIED));
            ASSERT_TRUE(pParty->pCharacters.rosterAt(49).inventory.tryAdd(ring));
            pParty->recordArtifactAcquisition(ring);
            EXPECT_TRUE(pParty->warlordRingClaimed);
            pParty->uNumGold = 12345;
            struct VisibilityFixture {
                size_t decoration;
                int slot;
                LevelDecorationFlags saved;
                LevelDecorationFlags restored;
            };
            std::vector<VisibilityFixture> visibility;
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                int slot = 0;
                for (size_t index = 0; index < pLevelDecorations.size(); ++index) {
                    auto &decor = pLevelDecorations[index];
                    if (decor.uEventID || !decor.IsInteractive() || slot >= 124)
                        continue;
                    if (visibility.size() < 4) {
                        const size_t which = visibility.size();
                        const bool zero = which % 2 == 0;
                        decor.uFlags |= LEVEL_DECORATION_VISIBLE_ON_MAP;
                        decor.uFlags &= ~LEVEL_DECORATION_INVISIBLE;
                        if (which >= 2)
                            decor.uFlags |= LEVEL_DECORATION_INVISIBLE;
                        engine->_persistentVariables.decorVars[slot] = zero ? 0 : decorationEventState(269);
                        auto restored = decor.uFlags;
                        if (zero)
                            restored |= LEVEL_DECORATION_INVISIBLE;
                        visibility.push_back({index, slot, decor.uFlags, restored});
                    }
                    ++slot;
                }
                ASSERT_EQ(visibility.size(), 4);
            }
            const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
            const auto dates = snapshotMM8DateSchedule();
            const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
                engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Restore control", dates};
            const auto packet = captureMM8FreshSession(source, resources);
            Blob bytes;
            serialize(packet, &bytes);
            const MM8StagedSession expected(bytes, resources);
            if (!expected.indoors()) {
                for (const auto &entry : visibility) {
                    EXPECT_EQ(expected.outdoorDelta()->decorationFlags.at(entry.decoration), std::to_underlying(entry.saved));
                    EXPECT_EQ(expected.outdoorDelta()->eventVariables.decorVars[entry.slot],
                              engine->_persistentVariables.decorVars[entry.slot]);
                }
                Blob rawDelta;
                serialize(*expected.outdoorDelta(), &rawDelta);
                OutdoorDelta_MM8 decoded;
                deserialize(rawDelta, &decoded, tags::context(static_cast<const OutdoorLocation_MM7 &>(*expected.outdoorBase())));
                EXPECT_EQ(decoded.decorationFlags, expected.outdoorDelta()->decorationFlags);
                Blob recoded;
                serialize(decoded, &recoded);
                EXPECT_EQ(recoded.str(), rawDelta.str());
            }
            EXPECT_EQ(expected.party().arenaState, ARENA_STATE_FIGHTING);
            EXPECT_EQ(expected.party().arenaLevel, ARENA_LEVEL_LORD);
            EXPECT_EQ(expected.party().armageddon_timer, 256_ticks);
            EXPECT_EQ(expected.party().armageddonDamage, 7);
            EXPECT_EQ(expected.party().armageddonForceCount, 0);
            EXPECT_TRUE(expected.party().warlordRingClaimed);
            EXPECT_TRUE(expected.party().pCharacters.rosterAt(49).architectAlchemyTraining);
            {
                std::string borrowed(bytes.str());
                const MM8StagedSession independent(Blob::view(borrowed), resources);
                std::fill(borrowed.begin(), borrowed.end(), '\0');
                Blob retained;
                serialize(independent.originalPacket(), &retained);
                EXPECT_EQ(retained.str(), bytes.str());
            }
            if (const char *path = std::getenv("ENROTH_MM8_RESTORE_WRITE")) {
                const std::filesystem::path file(path);
                ASSERT_EQ(file.parent_path().filename(), "saves");
                const auto root = file.parent_path().parent_path();
                const auto slot = file.filename().string();
                const std::span<const uint8_t> view(static_cast<const uint8_t *>(bytes.data()), bytes.size());
                mm8::writeSessionFile(GameTitle::MM8, root, slot, view, resources);
                auto selected = mm8::readSessionFile(GameTitle::MM8, root, slot, resources);
                ASSERT_TRUE(selected);
                EXPECT_FALSE(selected->fromBackup);
                EXPECT_EQ(selected->session->party().uNumGold, 12345);
                const std::string unchanged(Blob::fromFile(path).str());
                EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM7, root, slot, view, resources), std::invalid_argument);
                EXPECT_ANY_THROW(mm8::writeSessionFile(GameTitle::MM8, root, "foreign.mm7", view, resources));
                const std::array<uint8_t, 3> malformed = {1, 2, 3};
                EXPECT_ANY_THROW(mm8::writeSessionFile(GameTitle::MM8, root, slot, malformed, resources));
                MM8SaveEnvelope proposed;
                deserialize(bytes, &proposed);
                proposed.upsert("pending.bin", Blob::fromString("must not replace the primary"));
                Blob pending;
                serialize(proposed, &pending);
                EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, root, slot,
                    std::span<const uint8_t>(static_cast<const uint8_t *>(pending.data()), pending.size()), resources,
                    [](atomic_save::AtomicSaveStep step) {
                        if (step == atomic_save::AtomicSaveStep::BeforePrimaryReplace)
                            throw Exception("Synthetic MM8 pre-rename file fault");
                    }), Exception);
                EXPECT_EQ(Blob::fromFile(path).str(), unchanged);
                // Corrupt only a disposable fixture primary, then prove backup selection is read-only.
                const std::string backupSlot = "backup-" + slot;
                const auto backupPath = file.parent_path() / backupSlot;
                mm8::writeSessionFile(GameTitle::MM8, root, backupSlot, view, resources);
                mm8::writeSessionFile(GameTitle::MM8, root, backupSlot, view, resources);
                {
                    std::ofstream stream(backupPath, std::ios::binary);
                    stream << "corrupt disposable primary";
                    ASSERT_TRUE(stream);
                }
                auto recovered = mm8::readSessionFile(GameTitle::MM8, root, backupSlot, resources);
                ASSERT_TRUE(recovered);
                EXPECT_TRUE(recovered->fromBackup);
                EXPECT_EQ(recovered->session->party().uNumGold, 12345);
                EXPECT_EQ(Blob::fromFile(backupPath.string()).str(), "corrupt disposable primary");
                // Explicit fixture reset permits repeatable controls; the production reader never repairs it.
                std::ofstream reset(backupPath, std::ios::binary);
                reset.write(static_cast<const char *>(bytes.data()), bytes.size());
                ASSERT_TRUE(reset);
            }
            bool checkpointSeen = false;
            GameplayRandomState afterCheckpoint;
            mm8::testing::setRestorePreEventCheckpoint([&] {
                EXPECT_TRUE(gameTimer->isPaused());
                EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
                EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
                EXPECT_EQ(pParty->armageddon_timer, 0_ticks);
                EXPECT_EQ(pParty->armageddonDamage, 7);
                EXPECT_EQ(pParty->armageddonForceCount, 0);
                EXPECT_EQ(pParty->uNumArenaWins[ARENA_LEVEL_LORD], 17);
                EXPECT_TRUE(pParty->warlordRingClaimed);
                EXPECT_TRUE(pParty->pCharacters.rosterAt(49).architectAlchemyTraining);
                EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
                EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
                EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
                for (const auto &entry : visibility) {
                    EXPECT_EQ(pLevelDecorations.at(entry.decoration).eventVarId, entry.slot);
                    EXPECT_EQ(std::to_underlying(pLevelDecorations.at(entry.decoration).uFlags), std::to_underlying(entry.restored));
                    EXPECT_EQ(engine->_persistentVariables.decorVars[entry.slot],
                              expected.outdoorDelta()->eventVariables.decorVars[entry.slot]);
                }
                grng->random(1000000);
                afterCheckpoint = application->component<EngineRandomComponent>()->captureGameplayState();
                checkpointSeen = true;
            });
            grng->random(1000000); // The pending restore must replace this endpoint before its first callback.
            pParty->uNumGold = 1;
            pActors[0].radius = 1;
            pActors[0].moveSpeed = 1;
            mm8::beginSessionRestore(bytes, resources);
            GameUI_LoadPlayerPortraitsAndVoices();
            DoPrepareWorld(true, 1);
            mm8::testing::setRestorePreEventCheckpoint({});
            ASSERT_TRUE(checkpointSeen);
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), afterCheckpoint);
            ASSERT_NE(engine->_mm8SessionRestore, nullptr);
            mm8::completeSessionRestore();
            EXPECT_EQ(pParty->uNumGold, 12345);
            EXPECT_EQ(pParty->mm8BountyBoards, expected.party().mm8BountyBoards);
            EXPECT_EQ(pParty->pCharacters[0].sResMagicBase, 73);
            EXPECT_EQ(pParty->pCharacters[0].sResLightBase, 74);
            EXPECT_EQ(pParty->pCharacters[0].sResDarkBonus, 75);
            EXPECT_TRUE(pParty->pCharacters.rosterAt(49).inventory.find(ITEM_MM8_WARLORDS_RING));
            EXPECT_EQ(pParty->pos, expected.party().pos);
            EXPECT_EQ(pActors[0].radius, 91);
            EXPECT_EQ(pActors[0].moveSpeed, 86);
            EXPECT_EQ(pSpriteObjects.size(), expected.indoors() ? expected.indoorDelta()->spriteObjects.size() : expected.outdoorDelta()->spriteObjects.size());
            EXPECT_EQ(pParty->pCharacters.rosterSize(), 50);
            EXPECT_TRUE(gameTimer->isPaused());
            EXPECT_FALSE(engine->_pendingTransition);
            EXPECT_EQ(engine->_mm8SessionRestore, nullptr);
            EXPECT_NO_THROW(requireMM8ImportedSessionPacket(*pParty, expected.originalPacket()));
            const auto restoredMaps = captureMM8MapDeltas(pParty->GetPlayingTime());
            const auto restoredRng = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto restoredDates = snapshotMM8DateSchedule();
            const MM8FreshSessionSource restoredSource{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, restoredRng, restoredMaps,
                engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Restored control", restoredDates};
            EXPECT_NO_THROW(captureMM8RetainedSession(restoredSource, resources, expected.originalPacket()));
            completed = true;
        });
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick();
    ASSERT_TRUE(completed);
}

GAME_TEST(MM8Saves, RestoredOutdoorMapKeepsTheSavedSky) {
    // Loading an outdoor game keeps the sky the map had when the game was saved.
    createHero(game);
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    auto sky = tapes.custom([] { return pOutdoor->sky_texture ? pOutdoor->sky_texture->name() : std::string(); });
    test.startTaping();
    game.tick(); // Record the sky before the save.
    test.stopTaping(); // The loading screen draws frames while the map is half restored.
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        withMM8RestoreResources([&](const MM8SessionResources &resources) {
            pOutdoor->weather.skyTextureName = "sky02"; // A saved sky that differs from the sunsetclouds a fresh visit picks.
            const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
            const auto dates = snapshotMM8DateSchedule();
            const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
                engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Sky control", dates};
            Blob bytes;
            serialize(captureMM8FreshSession(source, resources), &bytes);
            pOutdoor->weather.skyTextureName = "sunsetclouds";
            mm8::beginSessionRestore(bytes, resources);
            GameUI_LoadPlayerPortraitsAndVoices();
            DoPrepareWorld(true, 1);
            mm8::completeSessionRestore();
            completed = true;
        });
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);
    test.startTaping();
    game.tick(); // Record the sky after the load.
    EXPECT_EQ(sky, tape("sunsetclouds", "sky02"));
}

GAME_TEST(MM8Saves, RestoredGameKeepsTheWornWarlordRingAndItsSkills) {
    // A loaded game keeps a worn championship ring in its slot, with its claim and its skills, and holds no ring of
    // another title. The ring still comes off after the load.
    createHero(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    pParty->pCharacters[0].setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(3));
    pParty->pCharacters[0].setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    Item ring;
    mm8::setItemIdIntoNull(&ring, ITEM_MM8_WARLORDS_RING, std::to_underlying(ITEM_IDENTIFIED));
    const InventoryEntry stored = pParty->pCharacters[0].inventory.tryAdd(ring);
    ASSERT_TRUE(stored);
    const Pointi storedCell = characterInventoryGridOrigin(GameTitle::MM8) + stored.geometry().topLeft() * 32 + Pointi(16, 16);
    pParty->recordArtifactAcquisition(ring); // Stands in for taking the ring from the championship reward chest.
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, storedCell);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180}); // The paperdoll body.
    game.tick();
    ASSERT_EQ(pParty->pCharacters[0].inventory.find(ITEM_MM8_WARLORDS_RING).slot(), ITEM_SLOT_RING1);
    game.goToGame();

    using Worn = std::tuple<ItemSlot, bool, bool>;
    using Skills = std::pair<CombinedSkillValue, CombinedSkillValue>;
    const auto worn = [](const Character &character) {
        const InventoryConstEntry entry = character.inventory.find(ITEM_MM8_WARLORDS_RING);
        return Worn(entry.slot(), entry && entry->IsIdentified(), entry && entry->IsBroken());
    };
    const auto skills = [](const Character &character) {
        return Skills(character.getActualSkillValue(SKILL_SWORD), character.getActualSkillValue(SKILL_ARMSMASTER));
    };
    const auto claims = [] {
        return std::array<bool, 3>{pParty->magisterRingClaimed, pParty->architectRingClaimed, pParty->warlordRingClaimed};
    };
    const Worn ringOn(ITEM_SLOT_RING1, true, false);
    const Worn ringOff(ITEM_SLOT_INVALID, false, false);
    const Skills withRing(CombinedSkillValue::novice(8), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    const Skills withoutRing(CombinedSkillValue::novice(3), CombinedSkillValue::none());
    const std::array<bool, 3> warlordClaimed = {false, false, true};
    auto savedWorn = charTapes.custom(0, worn);
    auto savedSkills = charTapes.custom(0, skills);
    auto savedClaims = tapes.custom(claims);
    test.startTaping();
    game.tick(); // Record the party before the save.
    test.stopTaping(); // The loading screen draws frames while the party is half restored.
    EXPECT_EQ(savedWorn, tape(ringOn));
    EXPECT_EQ(savedSkills, tape(withRing));
    EXPECT_EQ(savedClaims, tape(warlordClaimed));

    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        withMM8RestoreResources([&](const MM8SessionResources &resources) {
            const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
            const auto dates = snapshotMM8DateSchedule();
            const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
                engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Ring control", dates};
            Blob bytes;
            serialize(captureMM8FreshSession(source, resources), &bytes);
            mm8::beginSessionRestore(bytes, resources);
            GameUI_LoadPlayerPortraitsAndVoices();
            DoPrepareWorld(true, 1);
            mm8::completeSessionRestore();
            gameTimer->setPaused(false); // Ends the pause this routine started, as the Load menu does after a load.
            completed = true;
        });
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);

    auto loadedWorn = charTapes.custom(0, worn);
    auto loadedSkills = charTapes.custom(0, skills);
    auto loadedClaims = tapes.custom(claims);
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto magisterTape = tapes.totalItemCount(static_cast<ItemId>(797));
    auto architectTape = tapes.totalItemCount(static_cast<ItemId>(798));
    test.startTaping();
    game.tick(); // Record the party after the load.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, {610, 310}); // Shows the rings on the paperdoll.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {506, 218}); // The first ring slot.
    game.tick();
    test.stopTaping();
    EXPECT_EQ(loadedWorn, tape(ringOn, ringOff));
    EXPECT_EQ(loadedSkills, tape(withRing, withoutRing));
    EXPECT_EQ(loadedClaims, tape(warlordClaimed));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, ITEM_MM8_WARLORDS_RING));
    EXPECT_EQ(magisterTape, tape(0));
    EXPECT_EQ(architectTape, tape(0));
}

GAME_TEST(MM8Saves, DISABLED_FreshProcessMainMenuRestore) {
    MM_AT_SCOPE_EXIT(mm8::testing::setLoadGameOverride({}); mm8::testing::setRestorePreEventCheckpoint({});
                     mm8::testing::setRestoreCompletionCheckpoint({}));
    const char *path = std::getenv("ENROTH_MM8_RESTORE_READ");
    ASSERT_NE(path, nullptr);
    const std::filesystem::path file(path);
    bool selected = false;
    const bool fault = std::getenv("ENROTH_MM8_RESTORE_PUBLICATION_FAULT") != nullptr;
    const bool malformed = std::getenv("ENROTH_MM8_RESTORE_PREFLIGHT_FAULT") != nullptr;
    const bool worldFault = std::getenv("ENROTH_MM8_RESTORE_WORLD_FAULT") != nullptr;
    const bool completionFault = std::getenv("ENROTH_MM8_RESTORE_COMPLETION_FAULT") != nullptr;
    bool completionSeen = false;
    bool checkpointSeen = false;
    game.runGameRoutine([&] {
        mm8::testing::setRestorePreEventCheckpoint([&] {
            checkpointSeen = true;
            EXPECT_TRUE(gameTimer->isPaused());
            ASSERT_FALSE(pActors.empty());
            EXPECT_EQ(pActors[0].radius, 91);
            if (worldFault)
                throw Exception("Synthetic failure after world publication");
        });
        mm8::testing::setRestoreCompletionCheckpoint([&] {
            completionSeen = true;
            EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
            if (completionFault) {
                pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(0, 0), Sizei(20, 20));
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_MainMenu_ShowPartyCreationWnd);
                engine->_messageQueue->addMessageNextFrame(UIMSG_MainMenu_ShowPartyCreationWnd);
                throw Exception("Synthetic failure after callbacks opened world UI");
            }
        });
        mm8::testing::setLoadGameOverride([&](std::string_view) {
            std::optional<mm8::SessionFileCandidate> fileSession;
            withMM8RestoreResources([&](const MM8SessionResources &resources) {
                fileSession = mm8::readSessionFile(GameTitle::MM8, file.parent_path().parent_path(), file.filename().string(), resources);
                if (!fileSession)
                    throw Exception("The disposable MM8 session file is absent");
                Blob owned;
                serialize(fileSession->session->originalPacket(), &owned);
                mm8::beginSessionRestore(malformed ? Blob::fromString("not a save") : std::move(owned), resources);
            });
            // The reader's detached result outlives both its file buffer and the explicit resource arguments.
            EXPECT_EQ(fileSession->session->party().uNumGold, 12345);
            EXPECT_FALSE(fileSession->session->originalPacket().entries().empty());
            selected = true;
            if (fault)
                throw Exception("Synthetic failure after party publication");
            return true;
        });
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_QuickLoad);
    });
    if (!fault && !malformed) {
        for (int tick = 0; tick < 256 && (!checkpointSeen || engine->_mm8SessionRestore || (engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)); ++tick) {
            // The indoor reload script opens its authored conversation before gameplay input resumes.
            if (checkpointSeen && !engine->_mm8SessionRestore && current_screen_type == SCREEN_NPC_DIALOGUE)
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        EXPECT_FALSE(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT);
    }
    game.tick(3);
    game.runGameRoutine([&] {
        mm8::testing::setLoadGameOverride({});
        mm8::testing::setRestorePreEventCheckpoint({});
        mm8::testing::setRestoreCompletionCheckpoint({});
    });
    game.tick();
    EXPECT_EQ(selected, !malformed);
    EXPECT_EQ(checkpointSeen, !malformed && !fault);
    EXPECT_EQ(completionSeen, !malformed && !fault && !worldFault);
    EXPECT_FALSE(engine->_pendingTransition);
    EXPECT_EQ(engine->_mm8SessionRestore, nullptr);
    if (fault || malformed || worldFault || completionFault) {
        EXPECT_TRUE(gameTimer->isPaused());
        EXPECT_EQ(pPartyActionQueue->uNumActions, 0);
        EXPECT_FALSE(engineFlags & ENGINE_LOADING_SAVEGAME);
        EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
        EXPECT_EQ(pDialogueWindow, nullptr);
        EXPECT_FALSE(engine->_messageQueue->hasPendingForSave());
        EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
        EXPECT_TRUE(std::ranges::none_of(lWindowList, [](GUIWindow *window) { return window->eWindowType == WINDOW_DIALOGUE; }));
    } else {
        EXPECT_NO_THROW(retainMM8ImportedSessionBacking(*pParty));
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(std::getenv("ENROTH_MM8_RESTORE_INDOOR") ? "d05.blv" : "out01.odm"));
        EXPECT_EQ(pParty->uNumGold, 12345);
        EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
        EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
        EXPECT_EQ(pParty->uNumArenaWins[ARENA_LEVEL_LORD], 17);
        EXPECT_EQ(pParty->armageddon_timer, 0_ticks);
        EXPECT_EQ(pParty->armageddonDamage, 7);
        EXPECT_EQ(pParty->armageddonForceCount, 0);
        EXPECT_TRUE(pParty->warlordRingClaimed);
        EXPECT_TRUE(pParty->pCharacters.rosterAt(49).architectAlchemyTraining);
        EXPECT_EQ(pParty->pCharacters[0].sResMagicBase, 73);
        EXPECT_EQ(pParty->pCharacters[0].sResLightBase, 74);
        EXPECT_EQ(pParty->pCharacters[0].sResDarkBonus, 75);
        EXPECT_TRUE(pParty->pCharacters.rosterAt(49).inventory.find(ITEM_MM8_WARLORDS_RING));
        ASSERT_FALSE(pActors.empty());
        for (const auto &board : pParty->mm8BountyBoards) {
            EXPECT_TRUE(board.killed);
            EXPECT_EQ(board.target, pActors[0].monsterInfo.id);
        }
        EXPECT_EQ(pActors[0].radius, 91);
        EXPECT_EQ(pActors[0].moveSpeed, 86);
        EXPECT_EQ(pParty->pCharacters.rosterSize(), 50);
        EXPECT_FALSE(gameTimer->isPaused());
    }
}


GAME_TEST(MM8AuthoredItemPlacement, OriginalTempleNoFloorSourceIsRemovedByProductionPhysicsWithoutInventoryPublication) {
    IndoorLocation_MM8 base;
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read("d05.blv")), &base);
    IndoorDelta_MM8 delta;
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read("d05.dlv")), &delta,
        tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
    const Vec3i authoredPosition(11776, 2432, -384);
    const auto original = std::ranges::find(delta.spriteObjects, authoredPosition, &SpriteObject_MM7::position);
    ASSERT_NE(original, delta.spriteObjects.end());
    ASSERT_NE(original->objectDescId, 0);
    ASSERT_GT(original->containing_item.itemId, 0);
    const size_t sourceIndex = original - delta.spriteObjects.begin();
    ASSERT_NO_FATAL_FAILURE(createHero(game));
    ASSERT_NO_FATAL_FAILURE(travel(game, 501)); // Actual native entrance after one initialized game.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    const auto context = mm8::liveInventoryContext();
    const auto countOwned = [&] {
        int count = pParty->pPickedItem.itemId == static_cast<ItemId>(original->containing_item.itemId);
        for (const Character &body : pParty->pCharacters.roster())
            for (const auto entry : body.inventory.entries())
                count += entry->itemId == static_cast<ItemId>(original->containing_item.itemId);
        return count;
    };
    const int owned = countOwned();
    const auto activeAtSource = [&] {
        return std::ranges::count_if(pSpriteObjects, [&](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.vPosition == authoredPosition.toFloat();
        });
    };
    EXPECT_EQ(activeAtSource(), 0); // Normal entry has already advanced the first actual world update.
    game.runGameRoutine([&] {
        SpriteObject probe;
        const auto opaque = delta.opaqueSpriteSpellIds.empty() ? std::nullopt : delta.opaqueSpriteSpellIds.at(sourceIndex);
        reconstructMM8SpriteObject(*original, &probe, context, opaque);
        EXPECT_EQ(probe.vPosition, authoredPosition.toFloat());
        EXPECT_EQ(probe.containing_item.itemId, static_cast<ItemId>(original->containing_item.itemId));
        int boundingCandidates = 0;
        for (size_t index = 1; index < base.sectors.size(); ++index) {
            const auto &box = base.sectors[index].boundingBox;
            if (authoredPosition.x + 5 >= box.x1 && authoredPosition.x - 5 <= box.x2 &&
                authoredPosition.y + 5 >= box.y1 && authoredPosition.y - 5 <= box.y2 &&
                authoredPosition.z + 64 >= box.z1 && authoredPosition.z - 64 <= box.z2)
                ++boundingCandidates;
        }
        int nativeCandidateFaces = 0;
        int nativeContainingFaces = 0;
        int sourceOnEdge = 0;
        for (size_t index = 1; index < pIndoor->sectors.size(); ++index) {
            const auto &sector = pIndoor->sectors[index];
            if (!sector.boundingBox.intersectsCuboid(authoredPosition.toFloat(), Vec3f(5, 5, 64)))
                continue;
            // Native499F5F admits only floor/in-between-floor projections from a bounding candidate sector.
            for (const auto ids : {sector.floorIds, sector.portalIds}) {
                for (uint16_t id : ids) {
                    const auto &candidate = pIndoor->faces[id];
                    if (candidate.polygonType != POLYGON_Floor && candidate.polygonType != POLYGON_InBetweenFloorAndWall)
                        continue;
                    ++nativeCandidateFaces;
                    bool inside = false;
                    for (size_t v = 0; v < candidate.vertexIds.size(); ++v) {
                        const auto &a = base.vertices[candidate.vertexIds[v]];
                        const auto &b = base.vertices[candidate.vertexIds[(v + 1) % candidate.vertexIds.size()]];
                        const int64_t dx = b.x - a.x, dy = b.y - a.y;
                        const int64_t px = authoredPosition.x - a.x, py = authoredPosition.y - a.y;
                        const int64_t cross = dx * py - dy * px;
                        if (!cross && authoredPosition.x >= std::min(a.x, b.x) && authoredPosition.x <= std::max(a.x, b.x) &&
                            authoredPosition.y >= std::min(a.y, b.y) && authoredPosition.y <= std::max(a.y, b.y))
                            ++sourceOnEdge;
                        if ((a.y > authoredPosition.y) != (b.y > authoredPosition.y)) {
                            if (dy > 0 ? px * dy < py * dx : px * dy > py * dx)
                                inside = !inside;
                        }
                    }
                    nativeContainingFaces += inside;
                }
            }
        }
        EXPECT_EQ(nativeContainingFaces, 0); // Independent integer projection, not the port's Contains/floor oracle.
        EXPECT_EQ(sourceOnEdge, 0); // No floating versus native boundary tie can explain the missing floor.
        testing::Test::RecordProperty("original_sector_bounding_candidates", boundingCandidates);
        testing::Test::RecordProperty("native_candidate_floor_faces", nativeCandidateFaces);
        testing::Test::RecordProperty("native_containing_floor_faces", nativeContainingFaces);
        testing::Test::RecordProperty("native_source_on_polygon_edges", sourceOnEdge);
        testing::Test::RecordProperty("original_stored_sector", original->uSectorID);
        int sector = probe.uSectorID;
        int face = -1;
        const float floor = GetIndoorFloorZ(probe.vPosition, &sector, &face);
        testing::Test::RecordProperty("resolved_source_sector", sector);
        EXPECT_LE(floor, -30000); // Original authored source is below/outside a supported floor at this exact position.
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto collection = pParty->mm8ArtifactCollection;
        const size_t index = pSpriteObjects.size();
        pSpriteObjects.push_back(probe); // Declared replay of the exact original source, not a relocated repair.
        SpriteObject::updateObjectBLV(index);
        EXPECT_EQ(pSpriteObjects[index].uObjectDescID, 0);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
        EXPECT_EQ(countOwned(), owned);
    });
    EXPECT_EQ(activeAtSource(), 0);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("authored_positive_source_index", sourceIndex);
    testing::Test::RecordProperty("authored_native_item_number", original->containing_item.itemId);
}
