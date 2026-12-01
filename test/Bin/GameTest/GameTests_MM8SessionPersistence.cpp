#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"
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


static void dismissGreeting(EngineController &game) {
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
}

static void finishNativeLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Respond to the authored on-load conversation.
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("MM8 native load did not reach settled input");
}

static void loadNativeSlot(EngineController &game, std::string_view name) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishNativeLoad(game);
    dismissGreeting(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static MM8DateSchedule syntheticPersistentDateBank() {
    // The shipped campaign has no date instructions. This fixture proves the live bank's durable owner.
    auto dates = makeFreshMM8DateSchedule();
    dates.count = 2;
    dates.records[0].id = 0x3D01;
    dates.records[0].yearPlusOne = 0;
    dates.records[0].enabled = 1;
    dates.records[0].eventId = 60000;
    dates.records[0].triggerStep = 0;
    dates.records[1].lastFiringTicks = -777;
    dates.records[1].eventId = UINT32_MAX;
    dates.records[9].padding = {0x81, 0x7D};
    return dates;
}

GAME_TEST(MM8SessionPersistence, DISABLED_WriteNativeProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    createHero(game);
    dismissGreeting(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(ascii::noCaseEquals(pParty->pCharacters[0].name, "ari"));
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
    EXPECT_EQ(snapshotMM8DateSchedule().count, 0); // Actual new-game reset owns the process bank.
    restoreMM8DateSchedule(syntheticPersistentDateBank());
    travel(game, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    ASSERT_GT(vChests.size(), 4);
    const auto chestItems = [] {
        std::vector<ItemId> result;
        for (InventoryEntry entry : vChests[4].inventory.entries())
            result.push_back(entry->itemId);
        return result;
    };
    const auto templeItems = chestItems();
    const auto priorAuto = Blob::copy(ufs->read("saves/autosave.mm8"));
    ufs->write("saves/autosave.mm8", Blob::fromString("damaged auto slot"));
    travel(game, 501);
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), "damaged auto slot");
    travel(game, 501);
    EXPECT_EQ(chestItems(), templeItems); // RAM parking survives a refused disk autosave.
    ufs->write("saves/autosave.mm8", priorAuto);
    travel(game, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const auto autoSlot = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(autoSlot);
    EXPECT_TRUE(ascii::noCaseEquals(autoSlot->session->header().mapName(), "d05.blv"));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const int index = engine->config->gameplay.QuickSavesCount.value();
    const auto saved = ufs->read("saves/quicksave0.mm8");
    game.runGameRoutine([&] {
        engine->_messageQueue->addMessageNextFrame(UIMSG_OpenInventory);
        quickSaveGame();
        EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), index);
        EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), saved.str());
        EXPECT_TRUE(engine->_messageQueue->hasPendingForSave());
    });
    game.tick(3);
    if (current_screen_type != SCREEN_GAME) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 1); // Auto/quick slots cannot be overwritten manually.
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    for (const auto key : {PlatformKey::KEY_M, PlatformKey::KEY_M, PlatformKey::KEY_DIGIT_8}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    ASSERT_TRUE(candidate);
    EXPECT_TRUE(ascii::noCaseEquals(candidate->session->header().title(), "mm8"));
    Blob bytes;
    serialize(candidate->session->originalPacket(), &bytes);
    MM8SaveEnvelope packet;
    deserialize(bytes, &packet);
    packet.upsert("proof.bin", Blob::fromString("unknown extension survives actual menu reload and recapture"));
    serialize(packet, &bytes);
    mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources);
    EXPECT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
}

GAME_TEST(MM8SessionPersistence, DISABLED_ReloadNativeProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishNativeLoad(game);
    dismissGreeting(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(ascii::noCaseEquals(pParty->pCharacters[0].name, "ari"));
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(snapshotMM8DateSchedule(), syntheticPersistentDateBank());
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    auto packet = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(packet);
    EXPECT_EQ(packet->read("proof.bin").str(), "unknown extension survives actual menu reload and recapture");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_EQ(candidate->session->originalPacket().read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    EXPECT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishNativeLoad(game);
    dismissGreeting(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave1.mm8");
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    game.goToMainMenu();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishNativeLoad(game);
    dismissGreeting(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave1.mm8");
    loadNativeSlot(game, "autosave.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    loadNativeSlot(game, "save000.mm8");
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    Blob beforeReceipt;
    serialize(*retainMM8SessionPacket(*pParty), &beforeReceipt);
    ufs->write("saves/save000.mm8", Blob::fromString("damaged primary"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    EXPECT_EQ(current_screen_type, SCREEN_SAVEGAME); // A failed transaction cannot close the menu as a success.
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), "damaged primary");
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    Blob afterReceipt;
    serialize(*retainMM8SessionPacket(*pParty), &afterReceipt);
    EXPECT_EQ(afterReceipt.str(), beforeReceipt.str());
    game.pressGuiButton("SaveMenu_Cancel");
    game.tick(4);
    loadNativeSlot(game, "save000.mm8");
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), "damaged primary"); // Backup loading never repairs the source.
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    ufs->remove("saves/save000.mm8");
    loadNativeSlot(game, "save000.mm8"); // A backup-only slot remains discoverable through the actual menu.
    EXPECT_FALSE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    ufs->write("saves/save000.mm8", primary);
}

GAME_TEST(MM8SessionPersistence, DISABLED_VerifyRetainedNativeProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    loadNativeSlot(game, "save000.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_TRUE(ascii::noCaseEquals(pParty->pCharacters[0].name, "ari"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
    EXPECT_EQ(snapshotMM8DateSchedule(), syntheticPersistentDateBank());
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto packet = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(packet);
    EXPECT_EQ(packet->read("proof.bin").str(), "unknown extension survives actual menu reload and recapture");
}
