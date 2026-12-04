#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Image/Pcx.h"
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

// Declared persistence fixture, not 250 learned casts or campaign beacon acquisition.
// All expected fields/keys/pixels are independently defined here instead of copied from capture output.
static constexpr int64_t kProfileBeaconExpiry = 1000000000000LL;
static constexpr std::array<size_t, 5> kProfileBeaconInitialOrder = {0, 49, 7, 28, 12};
static constexpr std::array<size_t, 5> kProfileBeaconRetainedOrder = {0, 28, 7, 49, 12};

static Color profileBeaconColor(int roster, int slot) {
    return Color(roster + 1, slot + 1, 1 + 5 * roster + slot);
}

static std::string profileBeaconName(int roster, int slot) {
    return fmt::format("lloyd{:02}{}.pcx", roster, slot);
}

static std::string_view profileBeaconMapName(int slot) {
    return slot % 2 ? "d05.blv" : "out01.odm";
}

static int profileBeaconNativeMapIndex(int slot) {
    // Copy two indexes once per fresh process from original order, not the live context or sorted ls().
    static const std::array<int, 2> indexes = [] {
        std::array<int, 2> result = {-1, -1};
        LodReader games(dfs->read("data/games.lod"));
        for (size_t index = 1; index <= games.directoryEntryCount(); ++index)
            for (int map = 0; map < 2; ++map)
                if (ascii::noCaseEquals(games.entryNameAtDirectoryIndex(index), profileBeaconMapName(map)))
                    result[map] = static_cast<int>(index - 1);
        if (result[0] < 0 || result[1] < 0)
            throw Exception("Declared beacon fixture map is absent from the original Games directory");
        return result;
    }();
    return indexes[slot % 2];
}

static MM8CharacterBeacon expectedProfileBeacon(int roster, int slot) {
    return {kProfileBeaconExpiry + 5 * roster + slot,
            {1000 + 17 * roster + slot, -2000 - 3 * roster - slot, 300 + slot},
            7 * roster + slot, -20 + slot, static_cast<uint64_t>(0x7000 + 5 * roster + slot),
            profileBeaconNativeMapIndex(slot)};
}

class ProfileBeaconPreview final : public ImageLoader {
 public:
    ProfileBeaconPreview(int roster, int slot)
        : ImageLoader(nullptr, profileBeaconName(roster, slot)), _color(profileBeaconColor(roster, slot)) {}
    RgbaImage loadRgba() override { return RgbaImage::solid(_color, Sizei(92, 68)); }
    Sizei loadSize() override { return Sizei(92, 68); }
 private:
    Color _color;
};

static void expectProfileBeaconPixels(const RgbaImage &image, int roster, int slot) {
    ASSERT_EQ(image.size(), Sizei(92, 68));
    const Color expected = profileBeaconColor(roster, slot);
    EXPECT_TRUE(std::ranges::all_of(image.pixels(), [expected](Color pixel) { return pixel == expected; }));
}

static void seedProfileBeaconBank() {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    ASSERT_LT(pParty->GetPlayingTime().ticks(), kProfileBeaconExpiry);
    for (size_t roster : kProfileBeaconInitialOrder)
        if (roster != 0)
            pParty->pCharacters.rosterAt(roster) = pParty->pCharacters.rosterAt(0); // Declared occupied-body fixtures.
    pParty->pCharacters.setActiveRosterIds(kProfileBeaconInitialOrder);
    pParty->setActiveCharacterIndex(0); // Keep the original Ari-slot0 and menu continuation proof.
    GameUI_LoadPlayerPortraitsAndVoices();
    for (int roster = 0; roster < 50; ++roster) {
        auto &character = pParty->pCharacters.rosterAt(roster);
        for (int slot = 0; slot < 5; ++slot) {
            const auto expected = expectedProfileBeacon(roster, slot);
            LloydBeacon beacon;
            beacon.uBeaconTime = Time::fromTicks(expected.expireTimeTicks);
            beacon._partyPos = Vec3f(expected.position[0], expected.position[1], expected.position[2]);
            beacon._partyViewYaw = expected.yaw;
            beacon._partyViewPitch = expected.pitch;
            beacon.unknown = expected.unknown;
            beacon.mapId = pMapTable->GetMapInfo(profileBeaconMapName(slot));
            beacon.image = GraphicsImage::Create(std::make_unique<ProfileBeaconPreview>(roster, slot));
            character.vBeacons[slot] = std::move(beacon); // Explicit fixture placement, no learned-cast claim.
        }
    }
}

static void expectProfileLiveBeacons(const Party &party, std::span<const size_t> members = kProfileBeaconInitialOrder) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 50u);
    ASSERT_EQ(party.pCharacters.size(), members.size());
    for (size_t slot = 0; slot < members.size(); ++slot)
        EXPECT_EQ(party.pCharacters.rosterIdAt(slot), members[slot]);
    size_t checked = 0;
    for (int roster = 0; roster < 50; ++roster) {
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(fmt::format("roster={} beacon-slot={}", roster, slot));
            const auto &beacon = party.pCharacters.rosterAt(roster).vBeacons[slot];
            const auto expected = expectedProfileBeacon(roster, slot);
            ASSERT_TRUE(beacon.has_value());
            EXPECT_EQ(beacon->uBeaconTime.ticks(), expected.expireTimeTicks);
            EXPECT_EQ(beacon->_partyPos, Vec3f(expected.position[0], expected.position[1], expected.position[2]));
            EXPECT_EQ(beacon->_partyViewYaw, expected.yaw);
            EXPECT_EQ(beacon->_partyViewPitch, expected.pitch);
            EXPECT_EQ(beacon->unknown, expected.unknown);
            EXPECT_EQ(beacon->mapId, pMapTable->GetMapInfo(profileBeaconMapName(slot)));
            ASSERT_TRUE(beacon->image);
            EXPECT_EQ(beacon->image->size(), Sizei(92, 68));
            ASSERT_NO_FATAL_FAILURE(expectProfileBeaconPixels(beacon->image->rgba(), roster, slot));
            ++checked;
        }
    }
    EXPECT_EQ(checked, 250u);
}

static void expectProfilePacketBeacons(const MM8SaveEnvelope &packet, std::span<const size_t> members = kProfileBeaconInitialOrder) {
    const MM8PartyRecord raw(packet.read("party.bin"));
    const std::vector<int> expectedOrder(members.begin(), members.end());
    EXPECT_EQ(raw.activeRosterIndexes(), expectedOrder);
    std::set<std::string> expectedNames;
    size_t checked = 0;
    for (int roster = 0; roster < 50; ++roster) {
        const auto fields = readMM8CharacterBeacons(raw.character(roster));
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(fmt::format("raw-roster={} beacon-slot={}", roster, slot));
            EXPECT_EQ(fields.beacons[slot], expectedProfileBeacon(roster, slot));
            const std::string name = profileBeaconName(roster, slot);
            EXPECT_TRUE(expectedNames.insert(name).second);
            const auto bytes = packet.read(name);
            EXPECT_EQ(pcx::decodeSize(bytes), Sizei(92, 68));
            ASSERT_NO_FATAL_FAILURE(expectProfileBeaconPixels(pcx::decode(bytes), roster, slot));
            ++checked;
        }
    }
    std::set<std::string> actualNames;
    for (const auto &entry : packet.entries())
        if (entry.name.starts_with("lloyd") && entry.name.ends_with(".pcx"))
            EXPECT_TRUE(actualNames.insert(entry.name).second);
    EXPECT_EQ(actualNames, expectedNames);
    EXPECT_EQ(checked, 250u);
}

static void expectProfilePrimaryBeacons(std::string_view name, std::span<const size_t> members = kProfileBeaconInitialOrder) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    ASSERT_FALSE(candidate->fromBackup); // Successful primary proof must not silently select fallback.
    ASSERT_NO_FATAL_FAILURE(expectProfilePacketBeacons(candidate->session->originalPacket(), members));
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(candidate->session->party(), members));
}

static void expectProfileRawBackupBeacons() {
    MM8SaveEnvelope backup;
    deserialize(ufs->read("saves/save000.mm8.bak"), &backup);
    ASSERT_NO_FATAL_FAILURE(expectProfilePacketBeacons(backup));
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
    ASSERT_NO_FATAL_FAILURE(seedProfileBeaconBank());
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("quicksave0.mm8"));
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
    ASSERT_FALSE(candidate->fromBackup);
    ASSERT_NO_FATAL_FAILURE(expectProfilePacketBeacons(candidate->session->originalPacket()));
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(candidate->session->party()));
    EXPECT_TRUE(ascii::noCaseEquals(candidate->session->header().title(), "mm8"));
    Blob bytes;
    serialize(candidate->session->originalPacket(), &bytes);
    MM8SaveEnvelope packet;
    deserialize(bytes, &packet);
    packet.upsert("proof.bin", Blob::fromString("unknown extension survives actual menu reload and recapture"), MM8SaveOutputPolicy::PORT_SESSION);
    serialize(packet, &bytes);
    mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources);
    EXPECT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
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
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8"));
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    auto packet = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(packet);
    EXPECT_EQ(packet->read("proof.bin").str(), "unknown extension survives actual menu reload and recapture");
    game.runGameRoutine([] {
        const auto retainedPreview = pParty->pCharacters.rosterAt(28).vBeacons[4]->image;
        const std::array<size_t, 3> compacted = {0, 7, 28};
        pParty->pCharacters.setActiveRosterIds(compacted);
        pParty->setActiveCharacterIndex(0);
        ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, compacted));
        EXPECT_EQ(pParty->pCharacters[2].vBeacons[4]->image, retainedPreview);
        pParty->pCharacters.setActiveRosterIds(kProfileBeaconRetainedOrder);
        pParty->setActiveCharacterIndex(0);
        ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, kProfileBeaconRetainedOrder));
        EXPECT_EQ(pParty->pCharacters[1].vBeacons[4]->image, retainedPreview);
        GameUI_LoadPlayerPortraitsAndVoices();
    });
    game.tick();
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
    ASSERT_FALSE(candidate->fromBackup);
    ASSERT_NO_FATAL_FAILURE(expectProfilePacketBeacons(candidate->session->originalPacket(), kProfileBeaconRetainedOrder));
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(candidate->session->party(), kProfileBeaconRetainedOrder));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
    EXPECT_EQ(candidate->session->originalPacket().read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    EXPECT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("quicksave1.mm8", kProfileBeaconRetainedOrder));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishNativeLoad(game);
    dismissGreeting(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave1.mm8");
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, kProfileBeaconRetainedOrder));
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("quicksave1.mm8", kProfileBeaconRetainedOrder));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishNativeLoad(game);
    dismissGreeting(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave1.mm8");
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, kProfileBeaconRetainedOrder));
    loadNativeSlot(game, "autosave.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    // This autosave predates the explicit beacon fixture; do not require the populated bank here.
    loadNativeSlot(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, kProfileBeaconRetainedOrder));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8", kProfileBeaconRetainedOrder));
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
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), "damaged primary"); // Backup loading never repairs the source.
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    ufs->remove("saves/save000.mm8");
    loadNativeSlot(game, "save000.mm8"); // A backup-only slot remains discoverable through the actual menu.
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
    EXPECT_FALSE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    ufs->write("saves/save000.mm8", primary);
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8", kProfileBeaconRetainedOrder));
}

GAME_TEST(MM8SessionPersistence, DISABLED_VerifyRetainedNativeProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    loadNativeSlot(game, "save000.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_TRUE(ascii::noCaseEquals(pParty->pCharacters[0].name, "ari"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
    EXPECT_EQ(snapshotMM8DateSchedule(), syntheticPersistentDateBank());
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty, kProfileBeaconRetainedOrder));
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8", kProfileBeaconRetainedOrder));
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto packet = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(packet);
    EXPECT_EQ(packet->read("proof.bin").str(), "unknown extension survives actual menu reload and recapture");
}
