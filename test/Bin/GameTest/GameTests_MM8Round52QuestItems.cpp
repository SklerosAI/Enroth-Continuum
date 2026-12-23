#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8LatchTestHelpers.h"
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
    LedgerRow{602, "script global:188", "global:298"},
    LedgerRow{606, "chest d29#19 object d29#0", "out02:75"},
    LedgerRow{607, "object elemw#0", "out02:75"},
    LedgerRow{608, "chest d27#10 chest elema#0 object d27#0", "out02:75"},
    LedgerRow{609, "chest eleme#19 object eleme#0", "out02:75"},
    LedgerRow{613, "chest d20#1", "global:231"},
    LedgerRow{614, "object d21#0", "global:237"},
    LedgerRow{615, "chest d18#2", "global:225"},
    LedgerRow{616, "chest d07#4", "global:178"},
    LedgerRow{621, "actor d12#0", ""},
    LedgerRow{630, "chest d05#19", "global:183"},
    LedgerRow{631, "", ""},
    LedgerRow{632, "", "global:192"}, // Nagas drop it.
    LedgerRow{635, "object d11#0 object d11#1 object d11#10 object d11#11 object d11#2 object d11#3 object d11#4 "
                   "object d11#5 object d11#6 object d11#7 object d11#8 object d11#9", "global:197"},
    LedgerRow{636, "object out05#23 object out05#24 object out05#25", "global:214 global:217"},
    LedgerRow{637, "chest d08#1", "global:228"},
    LedgerRow{638, "chest d23#3", ""},
    LedgerRow{639, "", ""},
    LedgerRow{640, "", "global:243"}, // Wyverns drop it.
    LedgerRow{641, "", ""},
    LedgerRow{642, "", ""},
    LedgerRow{643, "chest out01#12 chest out01#13 chest out01#14 chest out01#15 chest out01#16 script global:250", "global:253"},
    LedgerRow{644, "chest out01#12 chest out01#13 script global:252", "global:255"},
    LedgerRow{645, "chest out01#12 chest out01#13 script global:254", "global:251"},
    LedgerRow{646, "script global:256", "global:259"},
    LedgerRow{647, "script global:258", "global:261"},
    LedgerRow{648, "script global:260", "global:257"},
    LedgerRow{650, "chest d07#11 chest d07#9 script global:264", "global:267"},
    LedgerRow{651, "script global:266", "global:263"},
    LedgerRow{654, "", "global:205"}, // Wasps drop it.
    LedgerRow{658, "chest d44#1", "global:656"},
    LedgerRow{659, "chest d45#1", "global:656"},
    LedgerRow{660, "chest d46#1", "global:656"},
};

struct LostBit {
    int bit; // The bit quests.txt names "I lost it" for the item.
    int item;
    std::string_view setters;
    std::string_view clearers;
    bool native; // Whether the Seer's native table pairs the bit with the item, rather than her side quest table.
};

constexpr std::array lostBits = {
    LostBit{205, 606, "d29:6 elemf:6", "out02:75", true},
    LostBit{206, 607, "elemw:6", "out02:75", true},
    LostBit{207, 608, "d27:6 elema:6", "out02:75", true},
    LostBit{208, 609, "eleme:6", "out02:75", true},
    LostBit{216, 621, "", "", true},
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
    // Waits out the hero's recovery.
    for (int frame = 0; frame < 300 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

void arrive(EngineController &game, std::string_view map, Vec3f arrival) {
    // Arrives where the map's shipped entrance puts the party.
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    game.teleportTo(pMapTable->GetMapInfo(map), arrival, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(map));
}

void takeFromChest(EngineController &game, int chestEvent, ItemId item) {
    // Opens the chest that the event opens, checks that the item lies on its grid and moves it to the hero's pack.
    for (int attempt = 0; attempt < 2 && chestWindow() == -1; ++attempt) {
        ASSERT_NO_FATAL_FAILURE(waitUntilReady(game));
        ASSERT_NO_FATAL_FAILURE(clickEvent(game, chestEvent));
        if (chestWindow() == -1)
            ASSERT_NO_FATAL_FAILURE(waitForTrapEffect(game)); // A failed disarm springs the trap and leaves the chest shut.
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

void fetchHerbPotion(EngineController &game) {
    // Takes Languid's quest and brings the Anointed Herb Potion from Smuggler's Cove to Ravenshore.
    ASSERT_NO_FATAL_FAILURE(visit(game, "out01.odm", 229, 79));
    ASSERT_NO_FATAL_FAILURE(ask(game, 0));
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

void lootActor(EngineController &game, int actorId) {
    // Swings at the monster until it falls, then clicks its corpse.
    pActors[actorId].hp = 1; // One blow fells it.
    for (int attack = 0; attack < 100 && !pActors[actorId].IsNotAlive(); ++attack) {
        const Vec3f target = pActors[actorId].pos;
        bool aimed = false;
        for (int octant = 0; octant < 8 && !aimed; ++octant) {
            const float angle = octant * std::numbers::pi_v<float> / 4;
            const std::optional<Vec3f> stand = standingSpot(target, Vec2f(std::cos(angle), std::sin(angle)), 200);
            if (!stand)
                continue;
            const Vec2f delta = target.xy() - stand->xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, *stand, yaw);
            pParty->velocity = Vec3f();
            try {
                game.pointMouseAtActor(actorId);
                aimed = true;
            } catch (const Exception &) {
                continue; // Something stands between the party and the monster on this side.
            }
        }
        ASSERT_TRUE(aimed);
        ASSERT_NO_FATAL_FAILURE(waitUntilReady(game));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actorId].aiState != Dead; ++frame)
        game.tick(); // The monster falls.
    ASSERT_EQ(pActors[actorId].aiState, Dead);
    game.pointMouseAtActor(actorId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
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
    const std::optional<Vec3f> ground = openGround();
    ASSERT_TRUE(ground);
    auto items = tapes.totalItemCount(item);
    auto gold = tapes.gold();
    auto topic = tapes.custom([&drop] { return topicAt(drop.npc, drop.slot); });
    test.startTaping();
    game.tick();

    for (int fallen = 0; fallen < 40 && droppedSprite(item) == -1; ++fallen) {
        game.teleportTo(engine->_currentLoadedMapId, *ground, 0);
        Actor *monster = game.spawnMonster(*ground + Vec3f(250, 0, 0), static_cast<MonsterId>(drop.monster), SPAWN_DUMMY);
        monster->monsterInfo.ac = 0;
        ASSERT_NO_FATAL_FAILURE(lootActor(game, monster->id));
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
    EXPECT_EQ(gold.adjacentDeltas(), tape(drop.gold));
    EXPECT_EQ(topic, tape(topicAt(drop.npc, drop.slot))); // The buyer keeps buying.
}

} // namespace quest_items_test

GAME_TEST(MM8Round52QuestItems, LedgerMatchesTheShippedData) {
    // Every quest item the campaign ledger lists lies where the ledger says and is taken by the events it names.
    // Items with no source are never rolled as loot either.
    namespace qi = quest_items_test;
    createClassProfileHero(game);
    std::map<int, std::set<std::string>> sources = qi::mapPlacements();
    std::map<int, std::set<std::string>> takers;
    for (const qi::Script &script : qi::scripts()) {
        qi::forEachInstruction(script.program, [&](int event, const EvtInstruction &ir) {
            const std::string at = fmt::format("{}:{}", script.name, event);
            if (ir.opcode == EVENT_Add && ir.data.variable_descr.type == VAR_PlayerItemInHands)
                sources[ir.data.variable_descr.value].insert("script " + at);
            if (ir.opcode == EVENT_GiveItem)
                sources[std::to_underlying(ir.data.give_item_descr.item_id)].insert("script " + at);
            if (ir.opcode == EVENT_SummonItem)
                sources[ir.data.summon_item_descr.item].insert("script " + at);
            if (ir.opcode == EVENT_Subtract && ir.data.variable_descr.type == VAR_PlayerItemInHands)
                takers[ir.data.variable_descr.value].insert(at);
        });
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
    // The Seer gives back a lost quest item only when its "I lost it" bit is in one of her tables and set. The Hearts'
    // bits are set when the party leaves their planes and the Prison Key's bit is never set. No script sets the bits of
    // six side quest items, the game sets them when the party first holds the item.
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
    quest_items_test::runErrand(game, test, tapes, {"out01.odm", 224, 89, 0, 182, 183, 630, 746, 628, 2000, 7500, 111, 51, 0,
                                                    {"d05.blv", Vec3f(-3008, -1696, 2464), 100}});
}

GAME_TEST(MM8Round52QuestItems, DrumOfVictory) {
    // Zelim asks for the Drum of Victory from the Naga Vault and pays for it once.
    quest_items_test::runErrand(game, test, tapes, {"out05.odm", 318, 274, 0, 223, 225, 615, 774, 670, 1500, 20000, 160, 0, 0,
                                                    {"d18.blv", Vec3f(-500, -1567, -63), 83}});
}

GAME_TEST(MM8Round52QuestItems, BoneOfDoom) {
    // Tantilion asks for the Bone of Doom from the Dire Wolf Den and pays for it once, in two sums.
    quest_items_test::runErrand(game, test, tapes, {"out06.odm", 384, 275, 0, 226, 228, 637, 775, 673, 9000, 7500, 166, 0, 0,
                                                    {"d08.blv", Vec3f(2157, 1003, 1), 82}});
}

GAME_TEST(MM8Round52QuestItems, PuzzleBox) {
    // Benefice asks for the Puzzle Box from the Mad Necromancer's Lab and pays for it once.
    quest_items_test::runErrand(game, test, tapes, {"out06.odm", 372, 276, 0, 229, 231, 613, 776, 676, 1500, 15000, 162, 0, 0,
                                                    {"d20.blv", Vec3f(-900, -127, 1), 82}});
}

GAME_TEST(MM8Round52QuestItems, VialOfGraveEarth) {
    // Hallien asks for the Vial of Grave Earth lying in the Vampire Crypt and pays for it once.
    quest_items_test::runErrand(game, test, tapes, {"out06.odm", 366, 277, 0, 235, 237, 614, 936, 682, 1500, 22000, 164, 0, 0,
                                                    {"d21.blv", Vec3f(-457, -1749, 1), 0}});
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
    // Arion Hunter gives the False Report once, and the Dread Pirate Stanley pays for it once and leaves his tavern.
    namespace qi = quest_items_test;
    constexpr ItemId report = static_cast<ItemId>(602);
    ASSERT_NO_FATAL_FAILURE(qi::begin(game));
    auto items = tapes.totalItemCount(report);
    auto gold = tapes.gold();
    auto experience = tapes.totalExperience();
    auto quest = tapes.questBit(static_cast<QuestBit>(117));
    auto lost = tapes.questBit(static_cast<QuestBit>(282));
    auto award = tapes.custom([] { return pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(61)]; });
    auto arion = tapes.custom([] { return qi::topicAt(4, 1); });
    auto stanley = tapes.custom([] { return pNPCStats->pNPCData[296].house; });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(qi::arrive(game, "d07.blv", Vec3f(-3800, 623, 1)));
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 201));
    pressSpace(game);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 4));
    ASSERT_NO_FATAL_FAILURE(qi::ask(game, 1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game)); // Pockets the report the topic put on the cursor.
    ASSERT_NO_FATAL_FAILURE(qi::visit(game, "out13.odm", 115, 296));
    ASSERT_NO_FATAL_FAILURE(qi::ask(game, 0));
    test.stopTaping();

    EXPECT_EQ(items, tape(0, 1, 0));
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
    ASSERT_NO_FATAL_FAILURE(qr::takeHeart(game, qr::hearts[1]));
    ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Leaving with the Heart sets its "I lost it" bit.
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(205)]);
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, heart));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldIntoTheSea(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([heart] { return seer_test::carriedCopies(heart); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL, heart));
    EXPECT_EQ(copies, tape(0, 1));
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
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(qi::fetchHerbPotion(game));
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
}
