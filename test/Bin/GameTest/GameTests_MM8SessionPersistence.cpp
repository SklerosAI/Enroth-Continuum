#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <numbers>
#include <set>
#include <span>
#include <string>
#include <string_view>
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
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/MM8ChestLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Image/Pcx.h"
#include "Library/Json/Json.h"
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

// Declared result/counter fixtures close file durability, not eleven actually played matches or campaign acquisition.
namespace arcomage_profile {

enum class State { PARTIAL, ELIGIBLE, COMPLETED_UNCLAIMED, COMPLETED_CLAIMED };
static constexpr std::array<bool, 11> kPartial = {true, false, true, false, true, false, true, false, true, false, true};
static constexpr int kPriorWins = 70000;
static constexpr int kPriorLosses = 80000;
static constexpr int kPartialWins = 70012;
static constexpr int kEligibleWins = 70017;
static constexpr int kLosses = 80011;
static constexpr uint64_t kInitialExperience = 1000;
// Independent aggregates of owned original native fees, not observed callback/capture output.
static constexpr int kPartialGold = 16100;
static constexpr int kEligibleGold = 29300;
static constexpr int kRewardChest = 18;
static constexpr int kTonk = 410;
static constexpr int kRing = 799;

static bool selected() {
    const char *scenario = std::getenv("MM8_ARCOMAGE_PROFILE_SCENARIO");
    if (!scenario)
        return false;
    if (std::string_view(scenario) != "champion-hand-in")
        throw Exception("Unknown MM8 Arcomage profile scenario");
    return true;
}

static bool completed(State state) {
    return state == State::COMPLETED_UNCLAIMED || state == State::COMPLETED_CLAIMED;
}

static bool claimed(State state) {
    return state == State::COMPLETED_CLAIMED;
}

static bool won(State state, int index) {
    return state != State::PARTIAL || kPartial[index];
}

static uint64_t little(std::string_view bytes, size_t offset, size_t width) {
    ASSERT_LE(width, 8u);
    ASSERT_LE(offset, bytes.size());
    ASSERT_LE(width, bytes.size() - offset);
    uint64_t result = 0;
    for (size_t byte = 0; byte < width; ++byte)
        result |= uint64_t(static_cast<unsigned char>(bytes[offset + byte])) << (8 * byte);
    return result;
}

static bool nativeBit(std::string_view bytes, size_t offset, int id) {
    ASSERT_GE(id, 1);
    ASSERT_LE(id, 512);
    return (little(bytes, offset + (id - 1) / 8, 1) & (0x80u >> ((id - 1) % 8))) != 0;
}

static int ringCount(const Party &party) {
    int result = 0;
    for (const Character &body : party.pCharacters.roster())
        result += static_cast<int>(std::ranges::distance(body.inventory.entries(static_cast<ItemId>(kRing))));
    return result;
}

static std::vector<std::string> packRecords(const MM8SaveEnvelope &packet) {
    const MM8PartyRecord raw(packet.read("party.bin"));
    std::vector<std::string> result;
    const auto hero = raw.character(0);
    for (int index = 0; index < MM8CharacterRecord::nativeItemCount; ++index) {
        const auto item = hero.rawItem(index);
        if (item.rawDword(MM8ItemDword::NUMBER))
            result.emplace_back(reinterpret_cast<const char *>(item.bytes().data()), item.bytes().size());
    }
    std::ranges::sort(result);
    return result;
}

static void expectRaw(const MM8SaveEnvelope &packet, State state) {
    SCOPED_TRACE(static_cast<int>(state));
    const Blob party = packet.read("party.bin");
    const auto bytes = party.str();
    ASSERT_EQ(bytes.size(), MM8PartyRecord::byteSize);
    for (int index = 0; index < 11; ++index)
        EXPECT_EQ(little(bytes, 0x7BF + index, 1), won(state, index) ? 1u : 0u) << index;
    EXPECT_EQ(little(bytes, 0x890, 4), state == State::PARTIAL ? kPartialWins : kEligibleWins);
    EXPECT_EQ(little(bytes, 0x894, 4), kLosses);
    EXPECT_EQ(little(bytes, 0x744, 4), state == State::PARTIAL ? kPartialGold : kEligibleGold);
    EXPECT_FALSE(nativeBit(bytes, 0x77F, 57)); // The actual door remains authored and accessible.
    EXPECT_EQ(nativeBit(bytes, 0x77F, 173), !completed(state));
    EXPECT_EQ(nativeBit(bytes, 0x77F, 174), state == State::ELIGIBLE);
    EXPECT_EQ(nativeBit(bytes, 0x77F, 175), completed(state));
    // Native character0 starts at2540, stride7464. These are independent raw scalar/bitmap oracles.
    EXPECT_EQ(little(bytes, 2540 + 0xA0, 8), kInitialExperience + (completed(state) ? 50000 : 0));
    for (int index = 0; index < 11; ++index)
        EXPECT_EQ(nativeBit(bytes, 2540 + 0x3C6, 64 + index), won(state, index)) << index;
    EXPECT_TRUE(nativeBit(bytes, 2540 + 0x3C6, 36));
    EXPECT_TRUE(nativeBit(bytes, 2540 + 0x3C6, 37));
    EXPECT_EQ(nativeBit(bytes, 2540 + 0x3C6, 41), completed(state));
    const Blob npc = packet.read("npcdata.bin");
    ASSERT_EQ(npc.size(), 551u * 76);
    EXPECT_EQ(little(npc.str(), kTonk * 76 + 20, 4), 262u);
    EXPECT_EQ(little(npc.str(), kTonk * 76 + 28, 4), 0u); // Original greeting is already0, not a changed witness.
    for (int index = 0; index < 6; ++index)
        EXPECT_EQ(little(npc.str(), kTonk * 76 + 40 + index * 4, 4), index == 1 && !completed(state) ? 597u : 0u);
    const Blob fork = packet.read("ec8fork.bin");
    EXPECT_EQ(little(fork.str(), 12, 4) & 2, claimed(state) ? 2u : 0u);
    const MM8PartyRecord raw(party);
    EXPECT_EQ(raw.activeRosterIndexes(), (std::vector<int>{0}));
    int physicalRings = 0;
    for (int roster = 0; roster < 50; ++roster) {
        const auto body = raw.character(roster);
        for (int index = 0; index < MM8CharacterRecord::nativeItemCount; ++index)
            physicalRings += body.rawItem(index).rawDword(MM8ItemDword::NUMBER) == kRing;
    }
    EXPECT_EQ(physicalRings, claimed(state) ? 1 : 0);
}

static void expectLive(const Party &party, const NPCData &npc, State state) {
    ASSERT_EQ(party.pCharacters.size(), 1u);
    EXPECT_EQ(party.pCharacters.rosterIdAt(0), 0u);
    EXPECT_TRUE(ascii::noCaseEquals(party.pCharacters[0].name, "ari"));
    for (int index = 0; index < 11; ++index) {
        EXPECT_EQ(party.mm8ArcomageWins[index], won(state, index)) << index;
        EXPECT_EQ(party.pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(64 + index)], won(state, index)) << index;
    }
    EXPECT_EQ(party.uNumArcomageWins, state == State::PARTIAL ? kPartialWins : kEligibleWins);
    EXPECT_EQ(party.uNumArcomageLoses, kLosses);
    EXPECT_EQ(party.GetGold(), state == State::PARTIAL ? kPartialGold : kEligibleGold);
    EXPECT_TRUE(std::ranges::none_of(party.pArcomageWins, [](bool value) { return value; }));
    EXPECT_FALSE(party._questBits[static_cast<QuestBit>(57)]);
    EXPECT_EQ(party._questBits[static_cast<QuestBit>(173)], !completed(state));
    EXPECT_EQ(party._questBits[static_cast<QuestBit>(174)], state == State::ELIGIBLE);
    EXPECT_EQ(party._questBits[static_cast<QuestBit>(175)], completed(state));
    const Character &hero = party.pCharacters[0];
    EXPECT_EQ(hero.experience, kInitialExperience + (completed(state) ? 50000 : 0));
    EXPECT_TRUE(hero._achievedAwardsBits[static_cast<AwardId>(36)]);
    EXPECT_TRUE(hero._achievedAwardsBits[static_cast<AwardId>(37)]);
    EXPECT_EQ(hero._achievedAwardsBits[static_cast<AwardId>(41)], completed(state));
    EXPECT_EQ(npc.house, static_cast<HouseId>(262));
    EXPECT_EQ(npc.greetingIndex, 0);
    EXPECT_EQ(npc.dialogue_1_evt_id, 0u);
    EXPECT_EQ(npc.dialogue_2_evt_id, completed(state) ? 0u : 597u);
    EXPECT_EQ(npc.dialogue_3_evt_id, 0u);
    EXPECT_EQ(npc.dialogue_4_evt_id, 0u);
    EXPECT_EQ(npc.dialogue_5_evt_id, 0u);
    EXPECT_EQ(npc.dialogue_6_evt_id, 0u);
    EXPECT_EQ(party.warlordRingClaimed, claimed(state));
    EXPECT_EQ(ringCount(party), claimed(state) ? 1 : 0);
}

static std::unique_ptr<MM8StagedSession> saved(std::string_view name, State state) {
    const auto &resources = engine->_mm8SessionResources->view();
    auto result = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    ASSERT_TRUE(result);
    ASSERT_FALSE(result->fromBackup) << name;
    EXPECT_TRUE(ascii::noCaseEquals(result->session->header().mapName(), "out02.odm"));
    expectRaw(result->session->originalPacket(), state);
    expectLive(result->session->party(), result->session->npcs().records.at(kTonk), state);
    return std::move(result->session);
}

static const Chest_MM7 &savedChest(const MM8StagedSession &session) {
    ASSERT_FALSE(session.indoors());
    ASSERT_NE(session.outdoorDelta(), nullptr);
    ASSERT_GT(session.outdoorDelta()->chests.size(), kRewardChest);
    return session.outdoorDelta()->chests[kRewardChest];
}

static Chest_MM7 liveChest() {
    ASSERT_GT(vChests.size(), kRewardChest);
    Chest_MM7 result;
    captureMM8Chest(vChests[kRewardChest], engine->_mm8SessionResources->view().inventory, &result);
    return result;
}

static std::string wireBytes(const Chest_MM7 &wire) {
    return std::string(reinterpret_cast<const char *>(&wire), sizeof(wire));
}

static std::string itemBytes(const Item_MM7 &item) {
    return std::string(reinterpret_cast<const char *>(&item), sizeof(item));
}

static std::vector<int> nativeContents(const Chest_MM7 &wire) {
    std::vector<int> result;
    for (const auto &item : wire.items)
        if (item.itemId && item.itemId != kRing)
            result.push_back(item.itemId);
    std::ranges::sort(result);
    return result;
}

static int ringIndex(const Chest_MM7 &wire) {
    int result = -1;
    for (int index = 0; index < 140; ++index)
        if (wire.items[index].itemId == kRing) {
            ASSERT_EQ(result, -1) << "Duplicate Warlord ring in the native reward chest";
            result = index;
        }
    return result;
}

static Pointi ringAnchor(const Chest_MM7 &wire, int index) {
    ASSERT_GE(index, 0);
    const int width = 9; // All eight original MM8 chest item grids are9x9.
    for (int cell = 0; cell < width * width; ++cell)
        if (wire.inventoryMatrix[cell] == index + 1)
            return Pointi(cell % width, cell / width);
    throw Exception("Saved Warlord ring has no native chest anchor");
}

static Chest_MM7 withoutRing(const Chest_MM7 &wire) {
    const int index = ringIndex(wire);
    ASSERT_GE(index, 0);
    const Pointi anchor = ringAnchor(wire, index);
    const int tail = -(anchor.y * 9 + anchor.x + 1);
    Chest_MM7 result = wire;
    for (int cell = 0; cell < 81; ++cell)
        if (result.inventoryMatrix[cell] == index + 1 || result.inventoryMatrix[cell] == tail)
            result.inventoryMatrix[cell] = 0;
    auto *bytes = reinterpret_cast<unsigned char *>(&result.items[index]);
    for (size_t byte = 0; byte < sizeof(Item_MM7); ++byte)
        if (byte != 0x19 && byte != 0x1B)
            bytes[byte] = 0; // Native reset preserves MAX/padding; never blanket-zero a retained owner.
    return result;
}

static void expectInactiveAndPadding(const MM8SaveEnvelope &baseline, const MM8SaveEnvelope &actual) {
    const Blob before = baseline.read("party.bin");
    const Blob after = actual.read("party.bin");
    EXPECT_EQ(before.str().substr(0x7CA, 5), after.str().substr(0x7CA, 5));
    for (int roster = 1; roster < 50; ++roster) {
        SCOPED_TRACE(roster);
        const size_t offset = 2540 + roster * 7464;
        EXPECT_EQ(before.str().substr(offset + 0xA0, 8), after.str().substr(offset + 0xA0, 8));
        EXPECT_EQ(before.str().substr(offset + 0x3C6, 64), after.str().substr(offset + 0x3C6, 64));
    }
}

static void expectLoaded(const MM8StagedSession &session, State state) {
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], state);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(savedChest(session)));
    for (int roster = 1; roster < 50; ++roster) {
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, session.party().pCharacters.rosterAt(roster).experience);
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster)._achievedAwardsBits,
                  session.party().pCharacters.rosterAt(roster)._achievedAwardsBits);
    }
}

static void useFace(EngineController &game, int eventId) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    const auto &faces = pOutdoor->faces;
    for (const auto &face : faces) {
        if (face.eventId != eventId || !face.Visible() || !face.Clickable() ||
            (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pOutdoor->vertices[vertex].z);
        // Aim at the authored face center. The low reward chest sits below the party's level gaze.
        const int distance = eventId == 99 ? 320 : 150;
        const Vec3f stand(center.x + normal.x * distance, center.y + normal.y * distance, floor + 1);
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, distance) *
            180 / std::numbers::pi), -40, 40);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
        pParty->velocity = Vec3f();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(2);
        return;
    }
    throw Exception("No actual outdoor face runs Arcomage event {}", eventId);
}

static std::string tonkTopic() {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_2);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

static void enterTonk(EngineController &game) {
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(57)]);
    useFace(game, 47); // Event48's house instruction is an unreachable tail after Exit; do not select it.
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(262));
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[kTonk], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick(2);
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[kTonk]);
}

static void chooseTonk(EngineController &game) {
    ASSERT_EQ(pNPCStats->pNPCData[kTonk].dialogue_2_evt_id, 597u);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[kTonk], 1);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, kTonk);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, 262);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 2);
    EXPECT_EQ(context->mm8NpcTopic->expectedEventId, 597);
    const auto id = tonkTopic();
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2); // Actual NPC UI owns execution; no direct global597 injection.
}

static void openReward(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    useFace(game, 99);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_NE(pGUIWindow_CurrentChest, nullptr);
    EXPECT_EQ(pGUIWindow_CurrentChest->chestId(), kRewardChest);
}

static void closeChest(EngineController &game) {
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pGUIWindow_CurrentChest, nullptr);
}

static void saveManual(EngineController &game, bool first) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!first) {
        const auto &slots = saveLoadMenu()->slots();
        const auto row = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
        ASSERT_NE(row, slots.end());
        const int index = static_cast<int>(row - slots.begin());
        ASSERT_LT(index, 10);
        game.pressGuiButton(fmt::format("SaveMenu_Slot{}", index));
        game.tick(2); // The menu loop consumes the posted slot-selection message on its next frame.
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    }
    game.pressGuiButton("SaveMenu_Save");
    if (first) {
        game.tick(3);
        for (PlatformKey key : {PlatformKey::KEY_M, PlatformKey::KEY_M, PlatformKey::KEY_DIGIT_8}) {
            game.pressAndReleaseKey(key);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
}

static void quicksave(EngineController &game, std::string_view name) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pGUIWindow_CurrentChest, nullptr); // QuickInput refuses open chest/dialogue/menu windows.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_FALSE(ufs->exists(fmt::format("saves/{}", name)));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists(fmt::format("saves/{}", name)));
}

static void noRepeatTonk(EngineController &game, State state) {
    ASSERT_TRUE(completed(state));
    enterTonk(game);
    EXPECT_TRUE(tonkTopic().empty());
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], state);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], state);
}

static void write(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    createHero(game);
    dismissGreeting(game);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    dismissGreeting(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    ASSERT_TRUE(mm8::isArcomageRewardChest(2, kRewardChest, engine->_localEventMap));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(57)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(173)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(174)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(175)]);
    ASSERT_FALSE(pParty->warlordRingClaimed);
    ASSERT_EQ(ringIndex(liveChest()), -1);
    const auto inactiveAwards = pParty->pCharacters.rosterAt(49)._achievedAwardsBits;
    const auto inactiveXp = pParty->pCharacters.rosterAt(49).experience;
    enterTonk(game);
    chooseTonk(game);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(173)]);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    pParty->uNumArcomageWins = kPriorWins;
    pParty->uNumArcomageLoses = kPriorLosses;
    pParty->SetGold(0);
    pParty->pCharacters[0].experience = kInitialExperience;
    for (int index = 0; index < 11; ++index) {
        const HouseId venue = static_cast<HouseId>(107 + index);
        recordArcomageGameResult(venue, false);
        if (kPartial[index]) {
            recordArcomageGameResult(venue, true);
            recordArcomageGameResult(venue, true);
        }
    }
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], State::PARTIAL);
    EXPECT_EQ(pParty->pCharacters.rosterAt(49)._achievedAwardsBits, inactiveAwards);
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).experience, inactiveXp);
    quicksave(game, "quicksave0.mm8");
    const auto partial = saved("quicksave0.mm8", State::PARTIAL);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(savedChest(*partial)));
    for (int index = 0; index < 11; ++index)
        if (!kPartial[index])
            recordArcomageGameResult(static_cast<HouseId>(107 + index), true);
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], State::ELIGIBLE);
    EXPECT_EQ(pParty->pCharacters.rosterAt(49)._achievedAwardsBits, inactiveAwards);
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).experience, inactiveXp);
    saveManual(game, true);
    saveManual(game, false); // Produce the required ordinary overwrite backup without packet mutation.
    const auto eligible = saved("save000.mm8", State::ELIGIBLE);
    expectInactiveAndPadding(partial->originalPacket(), eligible->originalPacket());
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(savedChest(*eligible)));
    MM8SaveEnvelope backup;
    deserialize(ufs->read("saves/save000.mm8.bak"), &backup);
    expectRaw(backup, State::ELIGIBLE);
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
}

static void continueProfile(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto partial = saved("quicksave0.mm8", State::PARTIAL);
    const auto eligible = saved("save000.mm8", State::ELIGIBLE);
    expectInactiveAndPadding(partial->originalPacket(), eligible->originalPacket());
    loadNativeSlot(game, "quicksave0.mm8");
    expectLoaded(*partial, State::PARTIAL);
    loadNativeSlot(game, "save000.mm8");
    expectLoaded(*eligible, State::ELIGIBLE);
    enterTonk(game);
    chooseTonk(game);
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], State::COMPLETED_UNCLAIMED);
    game.goToGame();
    openReward(game);
    const auto placed = liveChest();
    ASSERT_GE(ringIndex(placed), 0);
    EXPECT_EQ(nativeContents(placed), nativeContents(savedChest(*eligible)));
    EXPECT_FALSE(pParty->warlordRingClaimed); // Placement is distinct from actual acquisition.
    closeChest(game);
    quicksave(game, "quicksave1.mm8");
    const auto unclaimed = saved("quicksave1.mm8", State::COMPLETED_UNCLAIMED);
    EXPECT_EQ(wireBytes(savedChest(*unclaimed)), wireBytes(placed));
    EXPECT_EQ(packRecords(unclaimed->originalPacket()), packRecords(eligible->originalPacket()));
    expectInactiveAndPadding(partial->originalPacket(), unclaimed->originalPacket());
    openReward(game);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(placed));
    const int index = ringIndex(placed);
    const Pointi cell = ringAnchor(placed, index);
    game.pressAndReleaseButton(BUTTON_LEFT,
        mm8ChestScreenPoint(chestTable[vChests[kRewardChest].chestTypeId].inventoryOffset + cell * 32 + Pointi(16, 16)));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(kRing));
    ASSERT_TRUE(pParty->warlordRingClaimed);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Actual portrait input stows the cursor item.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    closeChest(game);
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], State::COMPLETED_CLAIMED);
    const auto expectedChest = withoutRing(placed);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(expectedChest));
    noRepeatTonk(game, State::COMPLETED_CLAIMED);
    openReward(game);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(expectedChest));
    EXPECT_EQ(ringIndex(liveChest()), -1);
    closeChest(game);
    saveManual(game, false); // Exactly one overwrite: backup must equal this process's incoming eligible primary.
    const auto acquired = saved("save000.mm8", State::COMPLETED_CLAIMED);
    EXPECT_EQ(wireBytes(savedChest(*acquired)), wireBytes(expectedChest));
    auto expectedPack = packRecords(eligible->originalPacket());
    expectedPack.push_back(itemBytes(placed.items[index]));
    std::ranges::sort(expectedPack);
    EXPECT_EQ(packRecords(acquired->originalPacket()), expectedPack);
    expectInactiveAndPadding(partial->originalPacket(), acquired->originalPacket());
    MM8SaveEnvelope backup;
    deserialize(ufs->read("saves/save000.mm8.bak"), &backup);
    expectRaw(backup, State::ELIGIBLE);
    EXPECT_EQ(packRecords(backup), packRecords(eligible->originalPacket()));
}

static void verify(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto partial = saved("quicksave0.mm8", State::PARTIAL);
    const auto unclaimed = saved("quicksave1.mm8", State::COMPLETED_UNCLAIMED);
    const auto acquired = saved("save000.mm8", State::COMPLETED_CLAIMED);
    expectInactiveAndPadding(partial->originalPacket(), unclaimed->originalPacket());
    expectInactiveAndPadding(partial->originalPacket(), acquired->originalPacket());
    const auto &placed = savedChest(*unclaimed);
    ASSERT_GE(ringIndex(placed), 0);
    const auto expectedChest = withoutRing(placed);
    EXPECT_EQ(wireBytes(savedChest(*acquired)), wireBytes(expectedChest));
    auto expectedPack = packRecords(unclaimed->originalPacket());
    expectedPack.push_back(itemBytes(placed.items[ringIndex(placed)]));
    std::ranges::sort(expectedPack);
    EXPECT_EQ(packRecords(acquired->originalPacket()), expectedPack);
    loadNativeSlot(game, "quicksave1.mm8");
    expectLoaded(*unclaimed, State::COMPLETED_UNCLAIMED);
    noRepeatTonk(game, State::COMPLETED_UNCLAIMED);
    openReward(game);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(placed));
    EXPECT_FALSE(pParty->warlordRingClaimed);
    closeChest(game); // Intentionally do not pick up or save in the retained verifier.
    loadNativeSlot(game, "save000.mm8");
    expectLoaded(*acquired, State::COMPLETED_CLAIMED);
    noRepeatTonk(game, State::COMPLETED_CLAIMED);
    openReward(game);
    EXPECT_EQ(wireBytes(liveChest()), wireBytes(expectedChest));
    EXPECT_EQ(ringIndex(liveChest()), -1);
    closeChest(game);
    expectLive(*pParty, pNPCStats->pNPCData[kTonk], State::COMPLETED_CLAIMED);
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    // The specialized runner requires every retained save/backup hash and byte count unchanged in this process.
}

} // namespace arcomage_profile

GAME_TEST(MM8SessionPersistence, DISABLED_WriteNativeProfile) {
    if (arcomage_profile::selected()) {
        ASSERT_NO_FATAL_FAILURE(arcomage_profile::write(game));
        return;
    }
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
    const auto priorBackup = Blob::copy(ufs->read("saves/autosave.mm8.bak"));
    ufs->write("saves/autosave.mm8", Blob::fromString("damaged auto slot"));
    ASSERT_FALSE(ufs->exists("quarantined-saves"));
    travel(game, 501);
    const auto rebuilt = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(rebuilt);
    EXPECT_FALSE(rebuilt->fromBackup);
    EXPECT_TRUE(ascii::noCaseEquals(rebuilt->session->header().mapName(), "d05.blv"));
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), priorBackup.str());
    ASSERT_EQ(ufs->ls("quarantined-saves").size(), 1);
    EXPECT_EQ(ufs->read("quarantined-saves/save-0000/autosave.mm8").str(), "damaged auto slot");
    const Json notice = Json::parse(ufs->read("quarantined-saves/save-0000/notice.json").str());
    EXPECT_EQ(notice.at("game").get<std::string>(), "mm8");
    EXPECT_EQ(notice.at("file").get<std::string>(), "autosave.mm8");
    ufs->remove("quarantined-saves"); // The reload gate refuses a profile entry its allowlist doesn't name.
    travel(game, 501);
    EXPECT_EQ(chestItems(), templeItems);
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
    if (arcomage_profile::selected()) {
        ASSERT_NO_FATAL_FAILURE(arcomage_profile::continueProfile(game));
        return;
    }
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
    ASSERT_FALSE(ufs->exists("quarantined-saves"));
    loadNativeSlot(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
    EXPECT_FALSE(ufs->exists("saves/save000.mm8")); // The Load menu moves a malformed save out of its list.
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    ASSERT_EQ(ufs->ls("quarantined-saves").size(), 1);
    EXPECT_EQ(ufs->read("quarantined-saves/save-0000/save000.mm8").str(), "damaged primary");
    const Json notice = Json::parse(ufs->read("quarantined-saves/save-0000/notice.json").str());
    EXPECT_EQ(notice.at("game").get<std::string>(), "mm8");
    EXPECT_EQ(notice.at("file").get<std::string>(), "save000.mm8");
    ufs->remove("quarantined-saves"); // The verify gate refuses a profile entry its allowlist doesn't name.
    EXPECT_EQ(retainMM8SessionPacket(*pParty)->read("proof.bin").str(),
        "unknown extension survives actual menu reload and recapture");
    loadNativeSlot(game, "save000.mm8"); // A backup-only slot remains discoverable through the actual menu.
    ASSERT_NO_FATAL_FAILURE(expectProfileLiveBeacons(*pParty));
    ASSERT_NO_FATAL_FAILURE(expectProfileRawBackupBeacons());
    EXPECT_FALSE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    ufs->write("saves/save000.mm8", primary);
    ASSERT_NO_FATAL_FAILURE(expectProfilePrimaryBeacons("save000.mm8", kProfileBeaconRetainedOrder));
}

GAME_TEST(MM8SessionPersistence, DISABLED_VerifyRetainedNativeProfile) {
    if (arcomage_profile::selected()) {
        ASSERT_NO_FATAL_FAILURE(arcomage_profile::verify(game));
        return;
    }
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
