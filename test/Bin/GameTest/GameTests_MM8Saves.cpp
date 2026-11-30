#include <algorithm>
#include <cmath>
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
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/FileSystem/Interface/FileSystem.h"

#include "Utility/Exception.h"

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
