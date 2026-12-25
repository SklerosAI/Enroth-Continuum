#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DarkElfPromotionTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8KnightRelocationTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8MinotaurPromotionTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "MM8SeerTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Seer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"
#include "Engine/mm7_data.h"

#include "Library/Lod/LodReader.h"

#include "Utility/String/Ascii.h"

namespace quest_items_test {

struct LedgerRow {
    int item;
    std::string_view sources; // Shipped map placements and the script events that give the item.
    std::string_view takers; // Script events that take the item from the party.
};

constexpr std::array ledger = {
    LedgerRow{516, "chest d19#0", ""},
    LedgerRow{519, "chest d41#13", ""},
    LedgerRow{539, "chest d20#2", "global:58"},
    LedgerRow{540, "actor out05#3", "global:62"},
    LedgerRow{541, "chest d41#1", "global:71"},
    LedgerRow{602, "script global:188", "global:298"},
    LedgerRow{603, "script global:46", "d13:131"},
    LedgerRow{604, "object d22#0", "d19:201"},
    LedgerRow{605, "chest d25#1", "global:49 global:64"},
    LedgerRow{606, "chest d29#19 object d29#0", "out02:75"},
    LedgerRow{607, "object elemw#0", "out02:75"},
    LedgerRow{608, "chest d27#10 chest elema#0 object d27#0", "out02:75"},
    LedgerRow{609, "chest eleme#19 object eleme#0", "out02:75"},
    LedgerRow{610, "script out02:75", ""},
    LedgerRow{611, "chest d40#0", "global:89"},
    LedgerRow{612, "script d26:131", "global:90"},
    LedgerRow{613, "chest d20#1", "global:231"},
    LedgerRow{614, "object d21#0", "global:237"},
    LedgerRow{615, "chest d18#2", "global:225"},
    LedgerRow{616, "chest d07#4", "global:178"},
    LedgerRow{617, "script global:21", "out01:453 out01:465"},
    LedgerRow{618, "chest out01#0", "out01:466 out01:467"},
    LedgerRow{619, "actor d06#0", ""},
    LedgerRow{620, "actor d12#1", ""},
    LedgerRow{621, "actor d12#0", ""},
    LedgerRow{623, "script global:50", "global:54"},
    LedgerRow{626, "object d05#0 object d05#1", "global:81"},
    LedgerRow{627, "chest d14#2", "global:90"},
    LedgerRow{628, "chest d20#0 chest d20#1 chest d20#2 chest d20#3 chest d20#4", "global:738 global:89"},
    LedgerRow{629, "script global:164 script global:165 script global:166", ""},
    LedgerRow{630, "chest d05#19", "global:183"},
    LedgerRow{631, "", ""},
    LedgerRow{632, "", "global:192"},
    LedgerRow{633, "", "global:185"},
    LedgerRow{634, "script d28:451", ""},
    LedgerRow{635, "object d11#0 object d11#1 object d11#10 object d11#11 object d11#2 object d11#3 object d11#4 object d11#5 object d11#6 "
               "object d11#7 object d11#8 object d11#9", "global:197"},
    LedgerRow{636, "object out05#23 object out05#24 object out05#25", "global:214 global:217"},
    LedgerRow{637, "chest d08#1", "global:228"},
    LedgerRow{638, "chest d23#3", ""},
    LedgerRow{639, "", ""},
    LedgerRow{640, "", "global:243"},
    LedgerRow{641, "", ""},
    LedgerRow{642, "", ""},
    LedgerRow{643, "chest out01#12 chest out01#13 chest out01#14 chest out01#15 chest out01#16 script global:250", "global:253"},
    LedgerRow{644, "chest out01#12 chest out01#13 script global:252", "global:255"},
    LedgerRow{645, "chest out01#12 chest out01#13 script global:254", "global:251"},
    LedgerRow{646, "script global:256", "global:259"},
    LedgerRow{647, "script global:258", "global:261"},
    LedgerRow{648, "script global:260", "global:257"},
    LedgerRow{649, "script global:262", "global:265"},
    LedgerRow{650, "chest d07#11 chest d07#9 script global:264", "global:267"},
    LedgerRow{651, "script global:266", "global:263"},
    LedgerRow{652, "chest d05#0", "global:19"},
    LedgerRow{653, "", "global:199"},
    LedgerRow{654, "", "global:205"},
    LedgerRow{655, "chest d07#10 chest d07#12 chest d07#13 chest d07#14 chest d07#7 chest d07#8 chest d07#9 script global:287 script out07:455", ""},
    LedgerRow{656, "object out02#81 object out02#82 object out03#94 object out03#95 object out04#38 object out04#39 object out05#20 object out05#21 "
               "object out05#22 object out06#30 object out06#31 object out07#35 object out07#36 object out07#37 object out07#38 object out08#0 "
               "object out08#1 script out07:455", ""},
    LedgerRow{657, "", ""},
    LedgerRow{658, "chest d44#1", "global:656"},
    LedgerRow{659, "chest d45#1", "global:656"},
    LedgerRow{660, "chest d46#1", "global:656"},
    LedgerRow{661, "actor out07#0", "out02:100"},
    LedgerRow{662, "chest d32#19", "out13:451"},
    LedgerRow{732, "script global:73", "global:71"},
    LedgerRow{741, "script global:20", "global:28"},
    LedgerRow{742, "script global:29", "global:32"},
};

struct LostBit {
    int bit; // The bit quests.txt names "I lost it" for the item.
    int item;
    std::string_view setters;
    std::string_view clearers;
    bool native; // Whether the Seer's native table pairs the bit with the item, rather than her side quest table.
};

constexpr std::array lostBits = {
    LostBit{199, 539, "d20:6", "", true},
    LostBit{200, 540, "out05:131", "", true},
    LostBit{201, 541, "d41:6", "", true},
    LostBit{202, 603, "global:46", "d13:131", true},
    LostBit{203, 604, "d22:451 d22:7", "d19:201", true},
    LostBit{204, 605, "d25:6", "global:49 global:64", true},
    LostBit{205, 606, "d29:6 elemf:6", "out02:75", true},
    LostBit{206, 607, "elemw:6", "out02:75", true},
    LostBit{207, 608, "d27:6 elema:6", "out02:75", true},
    LostBit{208, 609, "eleme:6", "out02:75", true},
    LostBit{209, 610, "out02:75", "", true},
    LostBit{210, 611, "d40:6", "", true},
    LostBit{211, 612, "d26:131", "", true},
    LostBit{212, 617, "global:21", "out02:1", true},
    LostBit{213, 618, "", "out02:1", true},
    LostBit{214, 619, "d06:7", "", true},
    LostBit{215, 620, "", "", true},
    LostBit{216, 621, "", "", true},
    LostBit{217, 623, "global:50", "global:54", true},
    LostBit{218, 626, "d05:6", "", true},
    LostBit{219, 627, "d14:9", "", true},
    LostBit{220, 629, "global:164 global:165 global:166", "out02:3", true},
    LostBit{221, 741, "global:20", "global:28", true},
    LostBit{222, 742, "global:29", "global:32", true},
    LostBit{224, 662, "d32:6", "out13:451", true},
    LostBit{245, 616, "", "global:178", false},
    LostBit{246, 615, "", "global:225", false},
    LostBit{247, 637, "", "global:228", false},
    LostBit{248, 614, "", "global:237", false},
    LostBit{249, 613, "", "global:231", false},
    LostBit{282, 602, "global:188", "global:298", false},
};

struct Script {
    std::string name;
    EvtProgram program;
};

std::vector<Script> scripts() {
    GameResourceArchive archive;
    archive.open(*dfs, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    std::set<std::string> names = {"global"};
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (file.ends_with(".odm") || file.ends_with(".blv"))
            names.insert(ascii::toLower(file.substr(0, file.size() - 4)));
    }
    std::vector<Script> result;
    for (const std::string &name : names)
        if (archive.exists(name + ".evt"))
            result.push_back({name, EvtProgram::load(engine->resources()->eventsData(name + ".evt"), GameTitle::MM8)});
    return result;
}

template<class Callback>
void forEachInstruction(const EvtProgram &program, Callback &&callback) {
    for (int event = 0; event <= 0xFFFF; ++event)
        if (program.hasEvent(event))
            for (const EvtInstruction &ir : program.function(event))
                callback(event, ir);
}

std::string join(const std::set<std::string> &parts) {
    std::string result;
    for (const std::string &part : parts)
        result += (result.empty() ? "" : " ") + part;
    return result;
}

template<class Delta>
void addPlacements(const std::string &map, const Delta &delta, std::map<int, std::set<std::string>> *sources) {
    for (size_t chest = 0; chest < delta.chests.size(); ++chest)
        for (const Item_MM7 &item : delta.chests[chest].items)
            if (item.itemId > 0)
                (*sources)[item.itemId].insert(fmt::format("chest {}#{}", map, chest));
    for (size_t object = 0; object < delta.spriteObjects.size(); ++object)
        if (delta.spriteObjects[object].containing_item.itemId > 0)
            (*sources)[delta.spriteObjects[object].containing_item.itemId].insert(fmt::format("object {}#{}", map, object));
    for (size_t actor = 0; actor < delta.actors.size(); ++actor) {
        if (delta.actors[actor].carriedItemId)
            (*sources)[delta.actors[actor].carriedItemId].insert(fmt::format("actor {}#{}", map, actor));
        for (const Item_MM7 &item : delta.actors[actor].items)
            if (item.itemId > 0)
                (*sources)[item.itemId].insert(fmt::format("actor {}#{}", map, actor));
    }
}

std::map<int, std::set<std::string>> mapPlacements() {
    // Items in the chests, on the ground and on the monsters of every map as it ships.
    std::map<int, std::set<std::string>> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        const bool indoor = file.ends_with(".blv");
        if (!indoor && !file.ends_with(".odm"))
            continue;
        const std::string stem = file.substr(0, file.size() - 4);
        const std::string deltaFile = stem + (indoor ? ".dlv" : ".ddm");
        if (!pGames_LOD->exists(deltaFile))
            continue;
        const std::string name = ascii::toLower(stem);
        if (indoor) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            auto delta = std::make_unique<IndoorDelta_MM8>();
            decodeMM8IndoorBase(pGames_LOD->read(file), base.get());
            decodeMM8IndoorDelta(pGames_LOD->read(deltaFile), *base, delta.get());
            addPlacements(name, *delta, &result);
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            auto delta = std::make_unique<OutdoorDelta_MM8>();
            decodeMM8OutdoorBase(pGames_LOD->read(file), base.get());
            decodeMM8OutdoorDelta(pGames_LOD->read(deltaFile), *base, delta.get());
            addPlacements(name, *delta, &result);
        }
    }
    return result;
}

bool isQuestBitStep(const EvtInstruction &ir, EvtOpcode opcode, int bit) {
    return ir.opcode == opcode && ir.data.variable_descr.type == VAR_QBits_QuestsDone && ir.data.variable_descr.value == bit;
}

int carried(ItemId item) {
    return seer_test::carriedCopies(item);
}

int topicAt(int npc, int slot) {
    const NPCData &data = pNPCStats->pNPCData[npc];
    return slot == 0 ? data.dialogue_1_evt_id : slot == 1 ? data.dialogue_2_evt_id : data.dialogue_3_evt_id;
}

DialogueId option(int slot) {
    return static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot);
}

void pressTopic(EngineController &game, int npc, unsigned int topic) {
    const NPCData &data = pNPCStats->pNPCData[npc];
    const std::array topics = {data.dialogue_1_evt_id, data.dialogue_2_evt_id, data.dialogue_3_evt_id,
                               data.dialogue_4_evt_id, data.dialogue_5_evt_id, data.dialogue_6_evt_id};
    const auto found = std::ranges::find(topics, topic);
    ASSERT_NE(found, topics.end()) << "NPC " << npc << " topic " << topic;
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, option(found - topics.begin())));
}

void beginPromotion(EngineController &game, Class family) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, family));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
}

void takeExit(EngineController &game, int event, std::string_view destination) {
    const MapId source = engine->_currentLoadedMapId;
    useEventFace(game, event, [=] { return offersDungeonDialog(event) || leavesMap(source); });
    if (offersDungeonDialog(event))
        game.pressGuiButton("Transition_Yes");
    finishDungeonTransition(game, pMapTable->GetMapInfo(destination));
}

std::string topicText(int text) {
    return pNPCTopics[text - 1].pText;
}

void begin(EngineController &game) {
    // A new party past the opening greeting, that monsters and chest traps can't hurt.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
}

void visit(EngineController &game, std::string_view town, int house, int npc) {
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, town, static_cast<HouseId>(house)));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

void ask(EngineController &game, int slot) {
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, option(slot)));
}

void waitUntilReady(EngineController &game) {
    for (int frame = 0; frame < 300 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

void arrive(EngineController &game, std::string_view map, Vec3f arrival) {
    // Arrives where the map's shipped entrance puts the party.
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    game.teleportTo(pMapTable->GetMapInfo(map), arrival, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(map));
}

std::optional<DoorState> idolDoorState() {
    if (uCurrentlyLoadedLevelType != LEVEL_INDOOR || pIndoor->filename != "d05.blv")
        return std::nullopt;
    const auto door = std::ranges::find(pIndoor->doors, 115u, &BLVDoor::doorId);
    return door == pIndoor->doors.end() ? std::nullopt : std::optional(door->state);
}

void openIdolChest(EngineController &game, int event) {
    constexpr int plate = 1315;
    ASSERT_EQ(pIndoor->faces.at(plate).eventId, 453);
    ASSERT_TRUE(pIndoor->faces.at(plate).Pressure_Plate());
    const Vec3f plateApproach = indoorFaceCenter(plate) + Vec3f(0, -192, 1);
    int sector = 0;
    int floor = -1;
    ASSERT_EQ(GetIndoorFloorZ(plateApproach + Vec3f(0, 0, pParty->radius), &sector, &floor), plateApproach.z - 1);
    ASSERT_EQ(floor, 1357);
    pParty->velocity = {};
    game.teleportTo(engine->_currentLoadedMapId, plateApproach, 90);
    ASSERT_EQ(idolDoorState(), DOOR_CLOSED);
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 12 && idolDoorState() == DOOR_CLOSED; ++frame)
        game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_EQ(idolDoorState(), DOOR_OPENING);
    for (int frame = 0; frame < 60 && idolDoorState() == DOOR_OPENING; ++frame)
        game.tick();
    ASSERT_EQ(idolDoorState(), DOOR_OPEN);

    constexpr Vec3f stand(10368, 3500, -639); // Floor beside the lightning plate.
    sector = 0;
    ASSERT_EQ(GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floor), stand.z - 1);
    ASSERT_EQ(floor, 1313);
    ASSERT_NO_FATAL_FAILURE(waitUntilReady(game));
    pParty->activeCharacter().setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_GRANDMASTER));
    constexpr int face = 3867;
    ASSERT_EQ(pIndoor->faces.at(face).eventId, event);
    clickChestFace(game, face, stand);
    ASSERT_EQ(chestWindow(), 19);
}

void takeFromChest(EngineController &game, int chestEvent, ItemId item) {
    if (pIndoor->filename == "d05.blv" && chestEvent == 100) {
        ASSERT_NO_FATAL_FAILURE(openIdolChest(game, chestEvent));
    } else {
        for (int attempt = 0; attempt < 2 && chestWindow() == -1; ++attempt) {
            ASSERT_NO_FATAL_FAILURE(waitUntilReady(game));
            ASSERT_NO_FATAL_FAILURE(clickEvent(game, chestEvent));
            if (chestWindow() == -1)
                ASSERT_NO_FATAL_FAILURE(waitForTrapEffect(game)); // A failed disarm springs the trap and leaves the chest shut.
        }
    }
    const int chest = chestWindow();
    ASSERT_NE(chest, -1);
    const auto entry = vChests[chest].inventory.find(item);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    clickChestCell(game, chest, entry.geometry().topLeft());
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

std::optional<Vec3f> standingSpot(Vec3f target, Vec2f direction, float distance) {
    // A spot on the floor or the ground at the distance from the target, or nothing when there is no floor there.
    Vec3f stand(target.x + direction.x * distance, target.y + direction.y * distance, target.z);
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        stand.z = pOutdoor->pTerrain.heightByPos(stand);
        return stand;
    }
    int sector = 0;
    int floorFace = -1;
    const float floor = GetIndoorFloorZ(Vec3f(stand.x, stand.y, target.z + 64), &sector, &floorFace);
    if (floor <= -29000 || floorFace == -1)
        return std::nullopt;
    stand.z = floor + 1;
    int standSector = 0;
    if (GetApproximateIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &standSector) <= -29000)
        return std::nullopt;
    return stand;
}

void pickUpFromGround(EngineController &game, ItemId item) {
    // Walks up to a copy of the item lying on the loaded map and clicks it.
    const int before = carried(item);
    for (int sprite = 0; sprite < std::ssize(pSpriteObjects); ++sprite) {
        if (!pSpriteObjects[sprite].uObjectDescID || pSpriteObjects[sprite].containing_item.itemId != item)
            continue;
        const Vec3f target = pSpriteObjects[sprite].vPosition;
        for (float distance : {150.0f, 250.0f}) {
            for (int octant = 0; octant < 8; ++octant) {
                const float angle = octant * std::numbers::pi_v<float> / 4;
                const std::optional<Vec3f> stand = standingSpot(target, Vec2f(std::cos(angle), std::sin(angle)), distance);
                if (!stand)
                    continue;
                const Vec2f delta = target.xy() - stand->xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(target.z - stand->z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, *stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtSprite(sprite);
                } catch (const Exception &) {
                    continue; // Something stands between the party and the item on this side.
                }
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                if (carried(item) == before + 1) {
                    if (pParty->pPickedItem.itemId == item) {
                        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // A full pack leaves it on the cursor.
                        game.tick();
                    }
                    return;
                }
            }
        }
    }
    FAIL() << "No copy of item " << std::to_underlying(item) << " on the ground can be picked up";
}

struct Find {
    std::string_view map;
    Vec3f arrival; // Where the map's shipped entrance puts the party.
    int chestEvent; // Event of the chest the item lies in, 0 when it lies on the ground.
};

void fetch(EngineController &game, const Find &find, ItemId item) {
    ASSERT_NO_FATAL_FAILURE(arrive(game, find.map, find.arrival));
    if (find.chestEvent)
        ASSERT_NO_FATAL_FAILURE(takeFromChest(game, find.chestEvent, item));
    else
        ASSERT_NO_FATAL_FAILURE(pickUpFromGround(game, item));
}

void expectQuestBookEntry(EngineController &game, const TestMultiTape<std::string> &drawn, QuestBit bit, bool shown) {
    const auto &text = pQuestTable[bit];
    ASSERT_FALSE(text.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    EXPECT_EQ(drawn.back().contains(text), shown);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

struct PromotionReward {
    Class from;
    Class to;
    int award;
    int experience;
    int journal;
    ItemId item;
    ItemId secondItem = ITEM_NULL;
};

void verifyPromotion(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const PromotionReward &reward,
                     const std::function<void()> &accept, const std::function<void()> &earn, const std::function<void()> &turnIn) {
    const auto journal = static_cast<QuestBit>(reward.journal);
    auto active = tapes.questBit(journal);
    auto clazz = tapes.custom([] { return pParty->pCharacters[0].classType; });
    auto award = tapes.custom([&] { return pParty->pCharacters[0]._achievedAwardsBits.test(static_cast<AwardId>(reward.award)); });
    auto experience = tapes.totalExperience();
    auto item = tapes.totalItemCount(reward.item);
    std::optional<TestTape<int>> second;
    if (reward.secondItem != ITEM_NULL)
        second.emplace(tapes.totalItemCount(reward.secondItem));
    auto book = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(accept());
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(expectQuestBookEntry(game, book, journal, true));
    ASSERT_NO_FATAL_FAILURE(earn());
    EXPECT_EQ(clazz.back(), reward.from);
    EXPECT_FALSE(award.back());
    const int64_t before = experience.back();
    ASSERT_NO_FATAL_FAILURE(turnIn());
    EXPECT_EQ(experience.back() - before, reward.experience);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(expectQuestBookEntry(game, book, journal, false));
    test.stopTaping();

    EXPECT_EQ(clazz, tape(reward.from, reward.to));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(active, tape(false, true, false));
    EXPECT_EQ(item, tape(0, 1, 0));
    if (second)
        EXPECT_EQ(*second, tape(0, 1, 0));
}

void fetchHerbPotion(EngineController &game) {
    // Takes Languid's quest and brings the Anointed Herb Potion from Smuggler's Cove to Ravenshore.
    ASSERT_NO_FATAL_FAILURE(visit(game, "out01.odm", 229, 79));
    ASSERT_NO_FATAL_FAILURE(ask(game, 0));
    autoSave(); // teleportTo leaves the loaded map without parking it.
    ASSERT_NO_FATAL_FAILURE(fetch(game, {"d07.blv", Vec3f(-3800, 623, 1), 85}, static_cast<ItemId>(616)));
    autoSave(); // teleportTo changes maps without parking the map the party leaves.
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(0, 0, 1000), 0);
}

struct Errand {
    std::string_view town; // Outdoor map of the giver's house.
    int house;
    int npc;
    int slot; // Topic slot of the giver's quest topics.
    int offer; // Topic that hands out the quest, 0 when the giver only takes the item.
    int handIn;
    int item;
    int refusedText;
    int thanksText;
    int gold;
    int experience;
    int quest; // Journal bit the offer sets and the hand-in clears, 0 for none.
    int award; // 0 for none.
    int after; // Topic the giver shows once the item is handed in.
    Find find;
};

constexpr Errand drumOfVictory = {
    "out05.odm", 318, 274, 0, 223, 225, 615, 774, 670, 1500, 20000, 160, 0, 0, {"d18.blv", {-500, -1567, -63}, 83}
};
constexpr Errand boneOfDoom = {
    "out06.odm", 384, 275, 0, 226, 228, 637, 775, 673, 9000, 7500, 166, 0, 0, {"d08.blv", {2157, 1003, 1}, 82}
};
constexpr Errand puzzleBox = {
    "out06.odm", 372, 276, 0, 229, 231, 613, 776, 676, 1500, 15000, 162, 0, 0, {"d20.blv", {-900, -127, 1}, 82}
};
constexpr Errand vialOfGraveEarth = {
    "out06.odm", 366, 277, 0, 235, 237, 614, 936, 682, 1500, 22000, 164, 0, 0, {"d21.blv", {-457, -1749, 1}, 0}
};

void runErrand(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const Errand &errand) {
    // Takes the quest, is refused without the item, fetches the item where it lies and hands it in.
    ASSERT_NO_FATAL_FAILURE(begin(game));
    const ItemId item = static_cast<ItemId>(errand.item);
    auto items = tapes.totalItemCount(item);
    auto gold = tapes.gold();
    auto experience = tapes.totalExperience();
    auto quest = tapes.custom([&errand] { return errand.quest && pParty->_questBits[static_cast<QuestBit>(errand.quest)]; });
    auto award = tapes.custom([&errand] {
        return errand.award && pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(errand.award)];
    });
    auto topic = tapes.custom([&errand] { return topicAt(errand.npc, errand.slot); });
    auto text = tapes.custom([] { return current_npc_text; });
    auto chest = tapes.custom([] { return chestWindow(); });
    auto idolDoor = tapes.custom(idolDoorState);
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(visit(game, errand.town, errand.house, errand.npc));
    if (errand.offer)
        ASSERT_NO_FATAL_FAILURE(ask(game, errand.slot));
    ASSERT_NO_FATAL_FAILURE(ask(game, errand.slot));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(fetch(game, errand.find, item));
    ASSERT_NO_FATAL_FAILURE(visit(game, errand.town, errand.house, errand.npc));
    ASSERT_NO_FATAL_FAILURE(ask(game, errand.slot));
    test.stopTaping();

    EXPECT_EQ(items, tape(0, 1, 0));
    if (item == static_cast<ItemId>(630)) {
        EXPECT_EQ(chest, tape(-1, 19, -1));
        EXPECT_EQ(idolDoor, tape(std::optional<DoorState>(), std::optional(DOOR_CLOSED), std::optional(DOOR_OPENING),
            std::optional(DOOR_OPEN), std::optional<DoorState>()));
    }
    EXPECT_EQ(gold.adjacentDeltas(), tape(errand.gold));
    if (errand.experience)
        EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{errand.experience}));
    else
        EXPECT_EQ(experience.size(), 1);
    EXPECT_EQ(quest, errand.quest ? tape(false, true, false) : tape(false));
    EXPECT_EQ(award, errand.award ? tape(false, true) : tape(false));
    if (errand.offer)
        EXPECT_EQ(topic, tape(errand.offer, errand.handIn, errand.after));
    else
        EXPECT_EQ(topic, tape(errand.handIn)); // The giver who offers nothing keeps buying.
    EXPECT_CONTAINS(text, topicText(errand.refusedText));
    EXPECT_EQ(text.back(), topicText(errand.thanksText));
}

void killDropActor(EngineController &game, int actorId, const TestTape<std::optional<AIState>> &state) {
    const Vec3f target = pActors[actorId].pos;
    auto stand = standingSpot(target, Vec2f(-1, 0), 280);
    ASSERT_TRUE(stand);
    const float dz = target.z + pActors[actorId].height / 2.0f - stand->z - pParty->eyeLevel;
    const int pitch = std::clamp<int>(std::lround(std::atan2(dz, 280.0f + pParty->_yawGranularity) * 180 / std::numbers::pi), -40, 40);
    pParty->velocity = {};
    game.teleportTo(engine->_currentLoadedMapId, *stand, 0, pitch);
    game.moveMouse(0, 0);
    for (int attack = 0; attack < 20 && !pActors[actorId].IsNotAlive(); ++attack) {
        ASSERT_NO_FATAL_FAILURE(waitUntilReady(game));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_TRUE(state.back() == Dying || state.back() == Dead);
}

struct Drop {
    int monster;
    int item;
    std::string_view town;
    int house;
    int npc;
    int slot;
    int gold;
};

std::optional<Vec3f> openGround() {
    // Middle of a dry, level and empty stretch of the loaded outdoor map, wide enough for a fight and its drops.
    constexpr int dry = 2; // Cells without water or shore on every side.
    for (int y = dry; y < 127 - dry; ++y) {
        for (int x = dry; x < 127 - dry; ++x) {
            const float height = pOutdoor->pTerrain.heightByGrid(Pointi(x, y));
            bool open = true;
            for (int dy = -dry; dy <= dry && open; ++dy)
                for (int dx = -dry; dx <= dry && open; ++dx)
                    open = !pOutdoor->pTerrain.isWaterOrShoreByGrid(Pointi(x + dx, y + dy)) &&
                        std::abs(pOutdoor->pTerrain.heightByGrid(Pointi(x + dx, y + dy)) - height) <= 64;
            if (!open)
                continue;
            const Vec2i corner = gridToWorld(Pointi(x, y));
            Vec3f pos(corner.x + 256, corner.y - 256, 0);
            if (std::abs(pos.x) > maxPartyAxisDistance - 1024 || std::abs(pos.y) > maxPartyAxisDistance - 1024)
                continue;
            const bool built = std::ranges::any_of(pOutdoor->pBModels, [&pos](const BSPModel &model) {
                const BBoxi &box = model.boundingBox;
                return pos.x > box.x1 - 1024 && pos.x < box.x2 + 1024 && pos.y > box.y1 - 1024 && pos.y < box.y2 + 1024;
            });
            if (built)
                continue;
            pos.z = pOutdoor->pTerrain.heightByPos(pos);
            return pos;
        }
    }
    return std::nullopt;
}

int droppedSprite(ItemId item) {
    for (int sprite = 0; sprite < std::ssize(pSpriteObjects); ++sprite)
        if (pSpriteObjects[sprite].uObjectDescID && pSpriteObjects[sprite].containing_item.itemId == item &&
            pSpriteObjects[sprite].vVelocity == Vec3f())
            return sprite;
    return -1;
}

void runDrop(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const Drop &drop) {
    // Fells monsters of the kind until one drops the item, picks the item up and sells it to the buyer.
    ASSERT_NO_FATAL_FAILURE(begin(game));
    const ItemId item = static_cast<ItemId>(drop.item);
    game.teleportTo(pMapTable->GetMapInfo(drop.town), Vec3f(0, 0, 1000), 0);
    quest_repairs_test::isolate();
    const std::optional<Vec3f> ground = openGround();
    ASSERT_TRUE(ground);
    auto items = tapes.totalItemCount(item);
    auto groundItems = tapes.custom([item] { return seer_test::droppedCopies(item); });
    auto gold = tapes.gold();
    auto topic = tapes.custom([&drop] { return topicAt(drop.npc, drop.slot); });
    int target = -1;
    auto state = tapes.custom([&target]() -> std::optional<AIState> {
        if (target < 0)
            return std::nullopt;
        return pActors[target].aiState;
    });
    test.startTaping();
    game.tick();

    for (int fallen = 0; fallen < 40 && droppedSprite(item) == -1; ++fallen) {
        game.teleportTo(engine->_currentLoadedMapId, *ground, 0);
        Vec3f spawn = *ground + Vec3f(250, 0, 0);
        spawn.z = pOutdoor->pTerrain.heightByPos(spawn);
        Actor *monster = game.spawnMonster(spawn, static_cast<MonsterId>(drop.monster), SPAWN_DUMMY);
        monster->hp = 1;
        monster->monsterInfo.ac = 0;
        monster->monsterInfo.goldDiceRolls = 0;
        monster->monsterInfo.treasureDropChance = 0;
        target = monster->id;
        ASSERT_NO_FATAL_FAILURE(killDropActor(game, target, state));
        target = -1;
        for (int frame = 0; frame < 100 && std::ranges::any_of(pSpriteObjects, [item](const SpriteObject &sprite) {
                 return sprite.uObjectDescID && sprite.containing_item.itemId == item && sprite.vVelocity != Vec3f();
             }); ++frame)
            game.tick(); // The dropped item flies and comes to rest.
    }
    ASSERT_NE(droppedSprite(item), -1);
    ASSERT_NO_FATAL_FAILURE(pickUpFromGround(game, item));
    ASSERT_NO_FATAL_FAILURE(visit(game, drop.town, drop.house, drop.npc));
    ASSERT_NO_FATAL_FAILURE(ask(game, drop.slot));
    test.stopTaping();

    EXPECT_EQ(items, tape(0, 1, 0));
    EXPECT_EQ(groundItems, tape(0, 1, 0));
    EXPECT_EQ(gold.adjacentDeltas(), tape(drop.gold));
    EXPECT_EQ(topic, tape(topicAt(drop.npc, drop.slot))); // The buyer keeps buying.
}

} // namespace quest_items_test

GAME_TEST(MM8Round52QuestItems, LedgerMatchesTheShippedData) {
    // The shipped quest-item catalog agrees with the world sources and the scripts that grant or consume them.
    namespace qi = quest_items_test;
    createClassProfileHero(game);
    std::map<int, std::set<std::string>> sources = qi::mapPlacements();
    std::map<int, std::set<std::string>> takers;
    const auto scripts = qi::scripts();
    ASSERT_EQ(scripts.size(), 62);
    for (const qi::Script &script : scripts) {
        qi::forEachInstruction(script.program, [&](int event, const EvtInstruction &ir) {
            const std::string at = fmt::format("{}:{}", script.name, event);
            if ((ir.opcode == EVENT_Add || ir.opcode == EVENT_Set) && ir.data.variable_descr.type == VAR_PlayerItemInHands)
                sources[ir.data.variable_descr.value].insert("script " + at);
            if (ir.opcode == EVENT_GiveItem)
                sources[std::to_underlying(ir.data.give_item_descr.item_id)].insert("script " + at);
            if (ir.opcode == EVENT_SummonItem)
                sources[ir.data.summon_item_descr.item].insert("script " + at);
            if (ir.opcode == EVENT_Subtract && ir.data.variable_descr.type == VAR_PlayerItemInHands)
                takers[ir.data.variable_descr.value].insert(at);
            if (ir.opcode == EVENT_SetActorItem || ir.opcode == EVENT_NPCSetItem) {
                if (ir.data.npc_item_descr.is_give)
                    sources[std::to_underlying(ir.data.npc_item_descr.item)].insert("script " + at);
                else
                    takers[std::to_underlying(ir.data.npc_item_descr.item)].insert(at);
            }
            if (ir.opcode == EVENT_RemoveItems)
                for (const qi::LedgerRow &row : qi::ledger)
                    if (row.item >= ir.data.items_count_descr.min_item && row.item <= ir.data.items_count_descr.max_item)
                        takers[row.item].insert(at);
        });
    }
    for (int item = 600; item <= 662; ++item) {
        const auto &definition = pItemTable->items[static_cast<ItemId>(item)];
        const bool questRecord = definition.baseValue == 0 && std::to_underlying(definition.spriteId) != 1;
        EXPECT_EQ(questRecord, std::ranges::contains(qi::ledger, item, &qi::LedgerRow::item)) << item;
    }
    for (const qi::LedgerRow &row : qi::ledger) {
        SCOPED_TRACE(row.item);
        EXPECT_EQ(qi::join(sources[row.item]), row.sources);
        EXPECT_EQ(qi::join(takers[row.item]), row.takers);
        if (row.sources.empty())
            for (int chance : pItemTable->items[static_cast<ItemId>(row.item)].uChanceByTreasureLvl)
                EXPECT_EQ(chance, 0);
    }
}

GAME_TEST(MM8Round52QuestItems, LostItBitsMatchTheSeer) {
    // The Seer tables agree with the quest bits the scripts set and clear. The party supplies the side errand bits
    // on acquisition. The False Report script also sets its own bit.
    namespace qi = quest_items_test;
    createClassProfileHero(game);
    std::map<int, std::set<std::string>> setters, clearers;
    for (const qi::Script &script : qi::scripts()) {
        qi::forEachInstruction(script.program, [&](int event, const EvtInstruction &ir) {
            for (const qi::LostBit &lost : qi::lostBits) {
                const std::string at = fmt::format("{}:{}", script.name, event);
                if (qi::isQuestBitStep(ir, EVENT_Add, lost.bit) || qi::isQuestBitStep(ir, EVENT_Set, lost.bit))
                    setters[lost.bit].insert(at);
                if (qi::isQuestBitStep(ir, EVENT_Subtract, lost.bit))
                    clearers[lost.bit].insert(at);
            }
        });
    }
    EXPECT_EQ(mm8::seerRules().recoveries.size(), std::ranges::count(qi::lostBits, true, &qi::LostBit::native));
    EXPECT_EQ(mm8::seerSideQuestRecoveries().size(), std::ranges::count(qi::lostBits, false, &qi::LostBit::native));
    for (const qi::LostBit &lost : qi::lostBits) {
        SCOPED_TRACE(lost.bit);
        EXPECT_EQ(qi::join(setters[lost.bit]), lost.setters);
        EXPECT_EQ(qi::join(clearers[lost.bit]), lost.clearers);
        const bool known = std::ranges::any_of(mm8::seerRules().recoveries, [&lost](const mm8::SeerRecovery &recovery) {
            return recovery.questBit == static_cast<QuestBit>(lost.bit) && recovery.item == static_cast<ItemId>(lost.item);
        });
        EXPECT_EQ(known, lost.native);
        const auto pairs = [&lost](const mm8::SeerSideQuestRecovery &recovery) {
            return recovery.lostBit == static_cast<QuestBit>(lost.bit) && recovery.item == static_cast<ItemId>(lost.item);
        };
        const bool side = std::ranges::any_of(mm8::seerSideQuestRecoveries(), pairs);
        EXPECT_EQ(side, !lost.native);
    }
}

GAME_TEST(MM8Round52QuestItems, AnointedHerbPotion) {
    // Languid asks for the Anointed Herb Potion from Smuggler's Cove and pays for it once.
    quest_items_test::runErrand(game, test, tapes, {"out01.odm", 229, 79, 0, 177, 178, 616, 745, 623, 2000, 7500, 109, 59, 0,
                                                    {"d07.blv", Vec3f(-3800, 623, 1), 85}});
}

GAME_TEST(MM8Round52QuestItems, IdolOfTheSnake) {
    // Hiss asks for the Idol of the Snake from the Abandoned Temple and pays for it once.
    engine->config->debug.NoActors.setValue(true); // The Couatls by the idol's chest would keep the party from opening it.
    quest_items_test::runErrand(game, test, tapes, {"out01.odm", 224, 89, 0, 182, 183, 630, 746, 628, 2000, 7500, 111, 51, 0,
                                                    {"d05.blv", {-3008, -1696, 2464}, 100}});
}

GAME_TEST(MM8Round52QuestItems, DrumOfVictory) {
    // Zelim asks for the Drum of Victory from the Naga Vault and pays for it once.
    quest_items_test::runErrand(game, test, tapes, quest_items_test::drumOfVictory);
}

GAME_TEST(MM8Round52QuestItems, BoneOfDoom) {
    // Tantilion asks for the Bone of Doom from the Dire Wolf Den and pays for it once, in two sums.
    quest_items_test::runErrand(game, test, tapes, quest_items_test::boneOfDoom);
}

GAME_TEST(MM8Round52QuestItems, PuzzleBox) {
    // Benefice asks for the Puzzle Box from the Mad Necromancer's Lab and pays for it once.
    quest_items_test::runErrand(game, test, tapes, quest_items_test::puzzleBox);
}

GAME_TEST(MM8Round52QuestItems, VialOfGraveEarth) {
    // Hallien asks for the Vial of Grave Earth lying in the Vampire Crypt and pays for it once.
    quest_items_test::runErrand(game, test, tapes, quest_items_test::vialOfGraveEarth);
}

GAME_TEST(MM8Round52QuestItems, DragonbaneFlower) {
    // Calindril asks a party that isn't allied with the dragons for a Dragonbane Flower growing in Garrote Gorge, and pays
    // for it once.
    quest_items_test::runErrand(game, test, tapes, {"out05.odm", 344, 231, 0, 213, 214, 636, 659, 771, 1500, 10000, 150, 57, 215,
                                                    {"out05.odm", Vec3f(0, 0, 1000), 0}});
}

GAME_TEST(MM8Round52QuestItems, RoyalWaspJelly) {
    // Schmecker buys every jar of Royal Wasp Jelly from the Wasp Nest.
    quest_items_test::runErrand(game, test, tapes, {"out04.odm", 339, 219, 2, 0, 197, 635, 769, 768, 1000, 0, 0, 0, 197,
                                                    {"d11.blv", Vec3f(-2192, -1840, -127), 0}});
}

GAME_TEST(MM8Round52QuestItems, FalseReport) {
    // Stanley pays for the False Report and leaves even if the party lost Arion's copy and recovered it from the Seer.
    namespace qi = quest_items_test;
    constexpr ItemId report = static_cast<ItemId>(602);
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    auto items = tapes.totalItemCount(report);
    auto gold = tapes.gold();
    auto experience = tapes.totalExperience();
    auto quest = tapes.questBit(static_cast<QuestBit>(117));
    auto lost = tapes.questBit(static_cast<QuestBit>(282));
    auto award = tapes.custom([] { return pParty->pCharacters[0]._achievedAwardsBits.test(static_cast<AwardId>(61)); });
    auto arion = tapes.custom([] { return qi::topicAt(4, 1); });
    auto stanley = tapes.custom([] { return pNPCStats->pNPCData[296].house; });
    auto text = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(qi::arrive(game, "d07.blv", Vec3f(-3800, 623, 1)));
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 201));
    pressSpace(game);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 4));
    ASSERT_NO_FATAL_FAILURE(qi::ask(game, 1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game)); // Pockets the report the topic put on the cursor.
    autoSave();
    ASSERT_NO_FATAL_FAILURE(qi::arrive(game, "out02.odm", {0, 0, 1000}));
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, report));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldIntoTheSea(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    ASSERT_EQ(text.back(), seer_test::recovered());
    if (pParty->pPickedItem.itemId == report)
        ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out13.odm", 115, 296));
    ASSERT_NO_FATAL_FAILURE(qi::ask(game, 0));
    test.stopTaping();

    EXPECT_EQ(items, tape(0, 1, 0, 1, 0));
    EXPECT_EQ(quest, tape(false, true, false));
    EXPECT_EQ(lost, tape(false, true, false));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(gold.adjacentDeltas(), tape(15000));
    EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{20000}));
    EXPECT_EQ(arion, tape(188, 189));
    EXPECT_EQ(stanley, tape(static_cast<HouseId>(115), static_cast<HouseId>(0)));
}

GAME_TEST(MM8Round52QuestItems, TradeGoods) {
    // Each cargo is bought from one trader and sold to the next, which takes it from the party and pays for it.
    namespace qi = quest_items_test;
    struct Leg {
        int item;
        int price;
        std::string_view buyTown;
        int buyHouse;
        int buyer;
        std::string_view sellTown;
        int sellHouse;
        int seller;
    };
    constexpr std::array<Leg, 8> legs = {{
        {643, 200, "out01.odm", 240, 279, "out02.odm", 251, 280},
        {644, 300, "out02.odm", 251, 280, "out03.odm", 313, 281},
        {645, 500, "out03.odm", 313, 281, "out01.odm", 240, 279},
        {646, 1000, "out07.odm", 395, 282, "out06.odm", 370, 283},
        {647, 1500, "out06.odm", 370, 283, "out13.odm", 436, 291},
        {648, 2000, "out13.odm", 436, 291, "out07.odm", 395, 282},
        {650, 6500, "out02.odm", 274, 293, "out08.odm", 452, 294},
        {651, 7500, "out08.odm", 452, 294, "out06.odm", 369, 292},
    }};
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    pParty->SetGold(20000); // Enough for every cargo.
    auto gold = tapes.gold();
    auto cargo = tapes.custom([&legs] {
        std::vector<int> result;
        for (const Leg &leg : legs)
            result.push_back(qi::carried(static_cast<ItemId>(leg.item)));
        return result;
    });
    test.startTaping();
    game.tick();
    for (const Leg &leg : legs) {
        SCOPED_TRACE(leg.item);
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, leg.buyTown, leg.buyHouse, leg.buyer));
        ASSERT_NO_FATAL_FAILURE(qi::ask(game, 0));
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, leg.sellTown, leg.sellHouse, leg.seller));
        ASSERT_NO_FATAL_FAILURE(qi::ask(game, 1));
    }
    test.stopTaping();

    const auto deltas = gold.adjacentDeltas();
    ASSERT_EQ(deltas.size(), 2 * legs.size());
    for (size_t i = 0; i < legs.size(); ++i) {
        SCOPED_TRACE(legs[i].item);
        EXPECT_EQ(deltas[2 * i], -legs[i].price);
        EXPECT_GT(deltas[2 * i + 1], 0); // The price the next trader pays depends on the day of the week.
    }
    ASSERT_EQ(cargo.size(), 2 * legs.size() + 1);
    for (size_t frame = 0; frame < cargo.size(); ++frame)
        for (size_t i = 0; i < legs.size(); ++i)
            EXPECT_EQ(cargo[frame][i], frame == 2 * i + 1 ? 1 : 0);
}

GAME_TEST(MM8Round52QuestItems, NagaHide) {
    // Nagas sometimes drop a Naga Hide, and Reaver buys it.
    quest_items_test::runDrop(game, test, tapes, {169, 632, "out02.odm", 267, 122, 1, 500});
}

GAME_TEST(MM8Round52QuestItems, WaspStingers) {
    // Wasp workers sometimes drop Wasp Stingers, and Veldon buys them.
    quest_items_test::runDrop(game, test, tapes, {118, 654, "out03.odm", 328, 163, 1, 500});
}

GAME_TEST(MM8Round52QuestItems, WyvernHorn) {
    // Wyverns sometimes drop a Wyvern Horn, and Xevius pays the advertised price.
    quest_items_test::runDrop(game, test, tapes, {121, 640, "out08.odm", 397, 187, 1, 1500});
}

GAME_TEST(MM8Round52QuestItems, DruidCircletOfPower) {
    // The Druid Circle's chest holds the Druid Circlet of Power on its grid, and the party can take it.
    namespace qi = quest_items_test;
    constexpr ItemId circlet = static_cast<ItemId>(638);
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    auto circlets = tapes.totalItemCount(circlet);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d23.blv", Vec3f(235, 2980, 673), 84}, circlet)); // out07.evt event 502.
    test.stopTaping();
    EXPECT_EQ(circlets, tape(0, 1));
}

GAME_TEST(MM8Round52QuestItems, SeerReturnsALostHeart) {
    // A Heart the party carried out of its plane and then lost at sea comes back from the Seer.
    namespace qr = quest_repairs_test;
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    constexpr ItemId heart = static_cast<ItemId>(606);
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto lost = tapes.questBit(static_cast<QuestBit>(205));
    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.totalItemCount(heart);
    test.startTaping();
    game.tick();
    autoSave();
    ASSERT_NO_FATAL_FAILURE(qr::takeHeart(game, qr::hearts[1]));
    ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Leaving with the Heart sets its "I lost it" bit.
    ASSERT_NO_FATAL_FAILURE(quest_items_test::waitUntilReady(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, heart));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldIntoTheSea(game));
    ASSERT_NO_FATAL_FAILURE(quest_items_test::waitUntilReady(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();
    EXPECT_EQ(lost, tape(false, true));
    EXPECT_CONTAINS(text, seer_test::recovered());
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_EQ(held, tape(ITEM_NULL, heart, ITEM_NULL, heart, ITEM_NULL));
    EXPECT_EQ(copies, tape(0, 1, 0, 1));
}

GAME_TEST(MM8Round52QuestItems, SeerReturnsALostHerbPotion) {
    // The Seer never gave back an Anointed Herb Potion lost at sea, so Languid's quest could no longer be finished.
    namespace qi = quest_items_test;
    constexpr ItemId potion = static_cast<ItemId>(616);
    auto &fix = engine->config->gameplay.FixMM8LostSideQuestItems;
    MM_AT_SCOPE_EXIT(fix.setValue(true));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(qi::begin(game));
        auto lost = tapes.questBit(static_cast<QuestBit>(245));
        auto potions = tapes.totalItemCount(potion);
        auto text = tapes.custom([] { return current_npc_text; });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(qi::fetchHerbPotion(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, potion));
        ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldIntoTheSea(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
        test.stopTaping();
        EXPECT_EQ(lost, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(potions, fixed ? tape(0, 1, 0, 1) : tape(0, 1, 0));
        EXPECT_EQ(text.back(), fixed ? seer_test::recovered() : seer_test::refused());
        EXPECT_EQ(held.back(), fixed ? potion : ITEM_NULL);
    }
}

GAME_TEST(MM8Round52QuestItems, SeerKeepsAHerbPotionLyingOnTheGround) {
    // An Anointed Herb Potion the party threw onto the ground isn't lost, so the Seer has nothing to give back.
    namespace qi = quest_items_test;
    constexpr ItemId potion = static_cast<ItemId>(616);
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    ASSERT_NO_FATAL_FAILURE(qi::fetchHerbPotion(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, potion));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldOntoOpenGround(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto onGround = tapes.custom([potion] { return seer_test::droppedCopies(potion); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(onGround, tape(1));
}

GAME_TEST(MM8Round52QuestItems, SeerGivesNothingForAHandedInHerbPotion) {
    // Once Languid has the Anointed Herb Potion, the Seer doesn't hand the party another one.
    namespace qi = quest_items_test;
    constexpr ItemId potion = static_cast<ItemId>(616);
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    auto lost = tapes.questBit(static_cast<QuestBit>(245));
    auto quest = tapes.questBit(static_cast<QuestBit>(109));
    auto potions = tapes.totalItemCount(potion);
    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(qi::fetchHerbPotion(game));
    autoSave();
    ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out01.odm", 229, 79));
    ASSERT_NO_FATAL_FAILURE(qi::ask(game, 0));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();
    EXPECT_EQ(lost, tape(false, true, false));
    EXPECT_EQ(quest, tape(false, true, false));
    EXPECT_EQ(potions, tape(0, 1, 0));
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_EQ(held.back(), ITEM_NULL);
}

GAME_TEST(MM8EarnedPromotions, ClericEarnsPriestOfLightWithTheTempleIdol) {
    // The Cleric accepts the quest and retrieves the idol before claiming the promotion.
    namespace qi = quest_items_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_CLERIC));
    const auto idol = static_cast<ItemId>(626);
    auto recovered = tapes.questBit(static_cast<QuestBit>(218));
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_CLERIC, CLASS_MM8_PRIEST_OF_LIGHT, 30, 35000, 78, idol}, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out07.odm", 390, 72));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 72, 78));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d05.blv", {-3008, -1696, 2464}, 0}, idol));
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out01.odm"));
        ASSERT_TRUE(recovered.back());
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out07.odm", 390, 72));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 72, 81));
    });
}

GAME_TEST(MM8EarnedPromotions, NecromancerEarnsLichWithTheLibraryTomeAndAChestJar) {
    // The promotion uses a jar from the laboratory and a tome from the library.
    namespace qi = quest_items_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_NECROMANCER));
    const auto tome = static_cast<ItemId>(611);
    const auto jar = static_cast<ItemId>(628);
    auto recovered = tapes.questBit(static_cast<QuestBit>(210));
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_NECROMANCER, CLASS_MM8_LICH, 34, 35000, 82, tome, jar}, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out06.odm", 355, 74));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 74, 86));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d20.blv", {-900, -127, 1}, 82}, jar));
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d40.blv", {-592, 624, 0}, 81}, tome));
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out01.odm"));
        ASSERT_TRUE(recovered.back());
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out06.odm", 355, 74));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 74, 89));
    });
}

GAME_TEST(MM8EarnedPromotions, VampireEarnsNosferatuWithTheCoffinAndTheSarcophagus) {
    // The Vampire leaves both dungeons with the paired prerequisites before the award.
    namespace qi = quest_items_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_VAMPIRE));
    pParty->pCharacters[0].inventory.clear(); // Empty pack for both burial items.
    const auto coffin = static_cast<ItemId>(627);
    const auto sarcophagus = static_cast<ItemId>(612);
    auto recovered = tapes.questBit(static_cast<QuestBit>(81));
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_VAMPIRE, CLASS_MM8_NOSFERATU, 32, 35000, 80, coffin, sarcophagus}, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out06.odm", 360, 75));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 75, 83));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d14.blv", {0, 0, 1}, 83}, coffin));
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out04.odm"));
        EXPECT_FALSE(recovered.back());
        ASSERT_NO_FATAL_FAILURE(qi::arrive(game, "d26.blv", {-4436, -6538, 317}));
        clickEvent(game, 131);
        ASSERT_EQ(pParty->pPickedItem.itemId, sarcophagus);
        ASSERT_TRUE(pParty->pCharacters[0].inventory.findSpace(pParty->pPickedItem));
        game.pressGuiButton("Game_Character1");
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out08.odm"));
        ASSERT_TRUE(recovered.back());
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out06.odm", 360, 75));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 75, 90));
    });
}

GAME_TEST(MM8EarnedPromotions, DarkElfEarnsPatriarchWithTheScrollIssuedForTheRescue) {
    // The Dark Elf obtains the rescuer's scroll from the quest topic before using it on the native statue.
    namespace qi = quest_items_test;
    namespace de = dark_elf_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_DARK_ELF));
    auto location = tapes.custom([] { return pNPCStats->pNPCData[de::initialNpc].house; });
    auto rescued = tapes.questBit(de::completionQuest);
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_DARK_ELF, CLASS_MM8_PATRIARCH, 19, 35000, 39, de::rescueItem}, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out03.odm", 304, 52));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 52, 22));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out07.odm", 391, 54));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 54, 27));
        if (pParty->pPickedItem.itemId == de::rescueItem)
            ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
        ASSERT_EQ(de::countItems(), 1);
        ASSERT_NO_FATAL_FAILURE(de::rescue(game));
        EXPECT_TRUE(rescued.back());
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, de::initialNpc, 25));
    });
    EXPECT_EQ(rescued, tape(false, true));
    EXPECT_EQ(location, tape(HOUSE_INVALID, static_cast<HouseId>(304), HOUSE_INVALID));
}

GAME_TEST(MM8EarnedPromotions, KnightEarnsChampionWithTheLabSwordAndItsWitness) {
    // The sword alone cannot open the reward topic. The laboratory witness leads the Knight to the report.
    namespace qi = quest_items_test;
    namespace kr = knight_relocation_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_KNIGHT));
    const auto report = static_cast<ItemId>(623);
    auto reportCopies = tapes.totalItemCount(report);
    auto reportReceived = tapes.questBit(kr::visibleQuest);
    auto swordFound = tapes.questBit(static_cast<QuestBit>(199));
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION, 23, 50000, 70, kr::questItem}, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out05.odm", 316, 62));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 62, 52));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d20.blv", {-900, -127, 1}, 83}, kr::questItem));
        useEventFace(game, 131, [] { return current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == 295; });
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 295, 54));
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out06.odm"));
        ASSERT_TRUE(swordFound.back());
        EXPECT_FALSE(reportReceived.back());

        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out02.odm", 285, 63));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 63, 50));
        if (pParty->pPickedItem.itemId == report)
            ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
        ASSERT_TRUE(reportReceived.back());
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(kr::enterHouse(game, kr::Site::MAIN_ROOM));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, kr::mainNpc, 58));
    });
    EXPECT_EQ(reportCopies, tape(0, 1));
    EXPECT_EQ(reportReceived, tape(false, true));
    EXPECT_EQ(swordFound, tape(false, true));
}

GAME_TEST(MM8EarnedPromotions, MinotaurEarnsLordWithTheAxeAndDaderossLetter) {
    // The promotion requires the recovered axe and the letter Dadeross issues for it.
    namespace qi = quest_items_test;
    ASSERT_NO_FATAL_FAILURE(qi::beginPromotion(game, CLASS_MM8_MINOTAUR));
    const auto axe = static_cast<ItemId>(541);
    const auto letter = static_cast<ItemId>(732);
    auto complete = tapes.questBit(static_cast<QuestBit>(87));
    const auto visitPromoter = [&] { ASSERT_NO_FATAL_FAILURE(minotaur_test::enterHouse(game)); };
    qi::verifyPromotion(game, test, tapes, {CLASS_MM8_MINOTAUR, CLASS_MM8_MINOTAUR_LORD, 28, 35000, 76, axe, letter}, [&] {
        ASSERT_NO_FATAL_FAILURE(visitPromoter());
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 71, 69));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, {"d41.blv", {-10528, -352, -896}, 82}, axe));
        ASSERT_NO_FATAL_FAILURE(qi::takeExit(game, 501, "out03.odm"));
        ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out01.odm", 173, 2));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 2, 72));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 2, 73));
        if (pParty->pPickedItem.itemId == letter)
            ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    }, [&] {
        ASSERT_NO_FATAL_FAILURE(visitPromoter());
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, 71, 71));
    });
    EXPECT_EQ(complete, tape(false, true));
}

GAME_TEST(MM8Round52QuestItems, LostErrandItemsCanBeRecoveredAndHandedInOnce) {
    // Four distinct errands can still be finished after their original quest items are lost at sea.
    namespace qi = quest_items_test;
    constexpr std::array rows = {
        std::pair{&qi::puzzleBox, 249}, std::pair{&qi::vialOfGraveEarth, 248},
        std::pair{&qi::drumOfVictory, 246}, std::pair{&qi::boneOfDoom, 247},
    };
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    for (const auto &[errand, lostBit] : rows) {
        const auto &row = *errand;
        SCOPED_TRACE(row.item);
        const auto item = static_cast<ItemId>(row.item);
        auto copies = tapes.totalItemCount(item);
        auto journal = tapes.questBit(static_cast<QuestBit>(row.quest));
        auto lost = tapes.questBit(static_cast<QuestBit>(lostBit));
        auto gold = tapes.gold();
        auto experience = tapes.totalExperience();
        auto text = tapes.custom([] { return current_npc_text; });
        auto topics = tapes.custom([errand] { return qi::topicAt(errand->npc, errand->slot); });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(seer_test::enterHouse(game, row.town, static_cast<HouseId>(row.house)));
        ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, row.npc));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, row.npc, row.offer));
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        autoSave();
        ASSERT_NO_FATAL_FAILURE(qi::fetch(game, row.find, item));
        autoSave();
        ASSERT_NO_FATAL_FAILURE(qi::arrive(game, "out02.odm", {0, 0, 1000}));
        ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, item));
        ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldIntoTheSea(game));
        ASSERT_EQ(copies.back(), 0);
        ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
        ASSERT_EQ(text.back(), seer_test::recovered());
        ASSERT_EQ(held.back(), item);
        ASSERT_EQ(copies.back(), 1);
        if (pParty->pPickedItem.itemId == item)
            ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::enterHouse(game, row.town, static_cast<HouseId>(row.house)));
        ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, row.npc));
        ASSERT_NO_FATAL_FAILURE(qi::pressTopic(game, row.npc, row.handIn));
        ASSERT_EQ(text.back(), qi::topicText(row.thanksText));
        ASSERT_EQ(copies.back(), 0);
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
        test.stopTaping();

        EXPECT_EQ(copies, tape(0, 1, 0, 1, 0));
        EXPECT_EQ(journal, tape(false, true, false));
        EXPECT_EQ(lost, tape(false, true, false));
        EXPECT_EQ(gold.adjacentDeltas(), tape(row.gold));
        EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{row.experience}));
        EXPECT_EQ(topics, tape(row.offer, row.handIn, row.after));
        EXPECT_NE(held.back(), item);
        EXPECT_EQ(text.back(), held.back() == ITEM_NULL ? seer_test::refused() : seer_test::recovered());
    }
}
