#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static constexpr std::array<size_t, 5> rewardWitnessParty = {0, 7, 11, 28, 49};
static constexpr ItemId heldLongsword = static_cast<ItemId>(1);

static void beginRewardWitness(EngineController &game) {
    // A fresh five-member game with Fortune's rerolls off.
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    pack_test::setOrder(rewardWitnessParty, 0);
}

static void fillRewardWitnessPacks(std::initializer_list<std::pair<int, int>> inputs) {
    // Empties every active member's inventory, puts each input item into the first member's pack the given number of
    // times, then fills every pack with a 1x1 filler.
    Item filler;
    for (int native = 2; native < 500 && filler.itemId == ITEM_NULL; ++native) {
        Item candidate;
        mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(native), 1);
        if (candidate.type() != ITEM_TYPE_GOLD && candidate.inventorySize() == Sizei(1, 1))
            filler = candidate;
    }
    ASSERT_NE(filler.itemId, ITEM_NULL);
    ASSERT_LT(std::to_underlying(filler.itemId), 177); // Below every item these tests count.
    for (Character &body : pParty->pCharacters)
        body.inventory.clear();
    for (const auto &[item, count] : inputs)
        for (int copy = 0; copy < count; ++copy)
            ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(item), 1));
    for (Character &body : pParty->pCharacters) {
        while (body.inventory.tryAdd(filler)) {}
        ASSERT_FALSE(body.inventory.findSpace(filler));
    }
}

static void holdLongsword(EngineController &game) {
    Item held;
    mm8::setItemIdIntoNull(&held, heldLongsword);
    game.runGameRoutine([&] { pParty->setHoldingItem(held); });
}

static int itemsOnGround(int lowest, int highest) {
    // Items with native numbers in the range that lie in the loaded map.
    return std::ranges::count_if(pSpriteObjects, [=](const SpriteObject &object) {
        const int id = std::to_underlying(object.containing_item.itemId);
        return object.uObjectDescID && id >= lowest && id <= highest;
    });
}

static int itemsHeld(int lowest, int highest) {
    // Items with native numbers in the range on the cursor and in every active member's inventory.
    const auto inRange = [=](const Item &item) {
        const int id = std::to_underlying(item.itemId);
        return id >= lowest && id <= highest;
    };
    int result = inRange(pParty->pPickedItem);
    for (const Character &member : pParty->pCharacters)
        for (InventoryConstEntry entry : member.inventory.entries())
            result += inRange(*entry);
    return result;
}

static int itemsEverywhere(int lowest, int highest) {
    // Items with native numbers in the range on the cursor, in every active member's inventory and in the loaded map.
    return itemsOnGround(lowest, highest) + itemsHeld(lowest, highest);
}

static void reloadGlobalEvents() {
    MM7_LoadLods();
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
}

static void enterAtStartPoint(EngineController &game, std::string_view map) {
    const MapId id = pMapTable->GetMapInfo(map);
    game.goToGame();
    game.teleportTo(id, {0, 0, 1000}, 0);
    const auto placement = MapDestination(id, MAP_START_POINT_PARTY).resolvePlacement();
    ASSERT_TRUE(placement);
    game.teleportTo(id, placement->pos, 0);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, id);
}

static bool pointMouseAtAnyPixelOf(EngineController &game, Pid target) {
    // Scans the viewport for a point where the interaction pick is the target. A sprite's opaque pixels can miss the
    // cross around its center that pointMouseAt* searches.
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    if (viewport == pPrimaryWindow->vButtons.end())
        return false;
    const Recti area = (*viewport)->rect;
    const int depth = engine->config->gameplay.MouseInteractionDepth.value();
    for (int y = area.y + 5; y < area.y + area.h; y += 10) {
        for (int x = area.x + 5; x < area.x + area.w; x += 10) {
            if (engine->PickMouse(depth, x, y, &vis_anything_filter, &vis_face_filter).pid != target)
                continue;
            game.moveMouse(Pointi(x, y));
            game.tick();
            if (engine->PickMouseForInteraction().pid == target)
                return true;
        }
    }
    return false;
}

static bool clickEventOnce(EngineController &game, int eventId) {
    // Clicks one visible decoration or face that runs the event and that the party can reach from a few steps away.
    // Clicks nothing and returns false when there is none.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    std::vector<Pid> targets;
    for (size_t i = 0; i < pLevelDecorations.size(); ++i)
        if (pLevelDecorations[i].uEventID == eventId)
            targets.push_back(Pid::decoration(i));
    const std::vector<BLVFace> &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (size_t i = 0; i < faces.size(); ++i)
        if (faces[i].eventId == eventId && faces[i].Clickable() && !faces[i].Invisible())
            targets.push_back(Pid::face(i));
    for (Pid target : targets) {
        Vec3f center;
        float floor = 0;
        std::vector<Vec2f> sides = {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1),
                                    Vec2f(-0.7f, -0.7f), Vec2f(0.7f, -0.7f), Vec2f(-0.7f, 0.7f), Vec2f(0.7f, 0.7f)};
        if (target.type() == OBJECT_Decoration) {
            const LevelDecoration &decoration = pLevelDecorations[target.id()];
            center = decoration.vPosition +
                Vec3f(0, 0, pDecorationTable->decoration(decoration.uDecorationDescID)->uDecorationHeight / 2);
            floor = decoration.vPosition.z;
        } else {
            const BLVFace &face = faces[target.id()];
            center = face.boundingBox.center();
            floor = face.boundingBox.z1;
            if (face.facePlane.normal.xy().length() >= 0.5f)
                sides = {face.facePlane.normal.xy() / face.facePlane.normal.xy().length()};
        }
        for (int distance : {120, 200, 300, 400}) {
            for (Vec2f side : sides) {
                const Vec3f stand(center.x + side.x * distance, center.y + side.y * distance, floor + 6);
                if (indoor && pIndoor->GetSector(stand) == 0)
                    continue; // This side is outside the dungeon.
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                bool aimed = true;
                try {
                    if (target.type() == OBJECT_Decoration)
                        game.pointMouseAtDecoration(target.id());
                    else
                        game.pointMouseAtFace(target.id());
                } catch (const Exception &) {
                    aimed = false;
                }
                if (!(aimed && engine->PickMouseForInteraction().pid == target) && !pointMouseAtAnyPixelOf(game, target))
                    continue; // Hidden from this side, or out of reach.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                return true;
            }
        }
    }
    return false;
}

static unsigned int &topicSlot(NPCData &npc, int slot) {
    std::array<unsigned int *, 6> slots = {&npc.dialogue_1_evt_id, &npc.dialogue_2_evt_id, &npc.dialogue_3_evt_id,
                                           &npc.dialogue_4_evt_id, &npc.dialogue_5_evt_id, &npc.dialogue_6_evt_id};
    return *slots[slot];
}

static GUIButton *topicButton(int slot) {
    // The open dialogue's button for the speaking NPC's topic slot, nullptr if the topic is hidden.
    if (!pDialogueWindow)
        return nullptr;
    const int option = std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot;
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [option](const GUIButton *candidate) {
        return (candidate->msg == UIMSG_SelectHouseNPCDialogueOption || candidate->msg == UIMSG_SelectNPCDialogueOption) &&
            candidate->msg_param == option;
    });
    return button == pDialogueWindow->vButtons.end() ? nullptr : *button;
}

static void pressTopic(EngineController &game, int slot) {
    GUIButton *button = topicButton(slot);
    ASSERT_NE(button, nullptr);
    const std::string id = button->id;
    game.pressGuiButton(id);
    game.tick();
}

namespace reward_witness_test {

struct ClickReward {
    std::string_view map;
    int event;
    int reward;
    int latch;
    int exit; // Door event back to the outside, 0 when the latch is party-wide.
    std::string_view outside;
    int entry; // Door event from the outside back in.
};

/**
 * Map clicks that hand an item to the cursor once and set a quest bit. Korbu's sarcophagus in d26 also hides its own
 * faces, so it can't be clicked again, even after leaving through the door and coming back.
 */
constexpr std::array<ClickReward, 5> clickRewards = {{
    {"out07.odm", 454, 332, 240, 0, "", 0},
    {"out13.odm", 454, 341, 285, 0, "", 0},
    {"out06.odm", 454, 332, 239, 0, "", 0},
    {"d28.blv", 451, 634, 237, 0, "", 0},
    {"d26.blv", 131, 612, 211, 501, "out08.odm", 503},
}};

struct Exchange {
    std::string_view map;
    int event;
    int input;
    int lowest; // Range of items the click accepts as its input.
    int highest;
    int reward; // 0 for the tree's random item, which can itself be one of the tree's inputs.
};

/** Map clicks that take one item from the pack and give another. A fixed exchange is clicked a second time. */
constexpr std::array<Exchange, 4> exchanges = {{
    {"out02.odm", 490, 222, 221, 271, 220},
    {"out13.odm", 494, 222, 221, 271, 220},
    {"out07.odm", 455, 183, 177, 186, 655},
    {"out07.odm", 455, 182, 177, 186, 0},
}};

struct TopicReward {
    std::string_view map;
    int house; // 0 for a street NPC met through the door event.
    int door;
    int npc;
    int slot;
    int event;
    int questBit; // Set before the visit, 0 for none.
    int relocate; // House the NPC is moved into before the visit, 0 to keep.
    std::array<int, 3> reagents; // Copies of items 200, 205 and 210 the topic takes.
    int prerequisite; // Item the topic needs in the pack and keeps, 0 for none.
    int price;
    int reward;
    int count;
    int latch; // Quest bit the reward sets, 0 for none.
    int replacement; // Topic event in the same slot after the reward.
    bool shownAfter; // Whether the slot still shows the same topic after the reward.
};

/** NPC topics that give items. A topic that stays shown is pressed a second time. */
constexpr std::array<TopicReward, 25> topicRewards = {{
    {"out01.odm", 225, 0, 33, 0, 14, 138, 0, {}, 0, 0, 222, 2, 0, 0, false},
    {"out01.odm", 173, 0, 2, 0, 20, 0, 0, {}, 0, 0, 741, 1, 3, 20, true},
    {"out01.odm", 173, 0, 1, 1, 21, 0, 0, {}, 0, 0, 617, 1, 7, 21, true},
    {"out01.odm", 173, 0, 2, 3, 73, 0, 0, {}, 541, 0, 732, 1, 0, 75, false},
    {"out02.odm", 0, 503, 3, 0, 29, 0, 0, {}, 0, 0, 742, 1, 9, 29, true},
    {"out04.odm", 177, 11, 7, 0, 46, 0, 177, {}, 0, 0, 603, 1, 61, 46, true},
    {"out02.odm", 285, 0, 63, 0, 50, 72, 0, {}, 0, 0, 623, 1, 73, 743, false},
    {"out01.odm", 241, 0, 78, 0, 175, 0, 0, {}, 0, 0, 373, 3, 101, 176, false},
    {"out01.odm", 230, 0, 88, 2, 181, 113, 0, {4, 2, 1}, 0, 0, 265, 1, 114, 0, false},
    {"d07.blv", 174, 201, 4, 1, 188, 0, 0, {}, 0, 0, 602, 1, 117, 189, false},
    {"out03.odm", 325, 0, 99, 2, 203, 115, 0, {2, 3, 3}, 0, 0, 264, 1, 116, 0, false},
    {"out04.odm", 337, 0, 186, 1, 207, 0, 0, {}, 0, 0, 256, 3, 142, 208, false},
    {"out04.odm", 333, 0, 160, 0, 212, 121, 0, {2, 4, 1}, 0, 0, 267, 1, 122, 212, false}, // Its quest bit hides it.
    {"out06.odm", 374, 0, 185, 2, 234, 123, 0, {1, 2, 4}, 0, 0, 266, 1, 124, 0, false},
    {"out07.odm", 393, 0, 232, 2, 240, 125, 0, {1, 4, 2}, 0, 0, 268, 1, 126, 0, false},
    {"out08.odm", 401, 0, 124, 2, 246, 133, 0, {2, 1, 4}, 0, 0, 269, 1, 134, 0, false},
    {"out01.odm", 240, 0, 279, 0, 250, 0, 0, {}, 0, 200, 643, 1, 259, 250, false},
    {"out02.odm", 251, 0, 280, 0, 252, 0, 0, {}, 0, 300, 644, 1, 260, 252, false},
    {"out03.odm", 313, 0, 281, 0, 254, 0, 0, {}, 0, 500, 645, 1, 261, 254, false},
    {"out07.odm", 395, 0, 282, 0, 256, 0, 0, {}, 0, 1000, 646, 1, 262, 256, false},
    {"out06.odm", 370, 0, 283, 0, 258, 0, 0, {}, 0, 1500, 647, 1, 263, 258, false},
    {"out13.odm", 436, 0, 291, 0, 260, 0, 0, {}, 0, 2000, 648, 1, 264, 260, false},
    {"out06.odm", 369, 0, 292, 0, 262, 0, 0, {}, 0, 5000, 649, 1, 265, 262, false},
    {"out02.odm", 274, 0, 293, 0, 264, 0, 0, {}, 0, 6500, 650, 1, 266, 264, false},
    {"out08.odm", 452, 0, 294, 0, 266, 0, 0, {}, 0, 7500, 651, 1, 267, 266, false},
}};

void meetTopicNpc(EngineController &game, const TopicReward &row) {
    // Opens the NPC's dialogue through the house door, or the street door event when the NPC has no house.
    if (row.house == 0) {
        game.goToGame();
        game.teleportTo(pMapTable->GetMapInfo(row.map), {0, 0, 1000}, 0);
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, row.door));
        pressSpace(game);
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_EQ(speakingNpcId, row.npc);
        return;
    }
    if (row.map.ends_with(".blv")) {
        ASSERT_NO_FATAL_FAILURE(enterAtStartPoint(game, row.map));
        ASSERT_TRUE(clickEventOnce(game, row.door));
    } else {
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, row.map, static_cast<HouseId>(row.house), row.door));
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    NPCData *npc = &pNPCStats->pNPCData[row.npc];
    const auto resident = std::ranges::find(houseNpcs, npc, &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, npc);
}

} // namespace reward_witness_test

GAME_TEST(MM8RewardWitnesses, LatchedMapClicksGiveTheirItemOnceWithFullPacksAndAHeldItem) {
    // Each latched map reward hands its item to the cursor once, the held item lands on the ground because every pack
    // is full, and clicking again gives nothing.
    namespace rw = reward_witness_test;
    for (const rw::ClickReward &row : rw::clickRewards) {
        SCOPED_TRACE(fmt::format("{} {}", row.map, row.event));
        ASSERT_NO_FATAL_FAILURE(beginRewardWitness(game));
        ASSERT_NO_FATAL_FAILURE(fillRewardWitnessPacks({}));
        ASSERT_NO_FATAL_FAILURE(enterAtStartPoint(game, row.map));
        ASSERT_NO_FATAL_FAILURE(holdLongsword(game));
        auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto packs = tapes.custom([] { return ore_test::ownedItems(*pParty); });
        auto groundHeld = tapes.custom([] { return itemsOnGround(1, 1); });
        auto rewards = tapes.custom([&row] { return itemsEverywhere(row.reward, row.reward); });
        auto latch = tapes.questBit(static_cast<QuestBit>(row.latch));
        test.startTaping();
        game.tick();

        ASSERT_TRUE(clickEventOnce(game, row.event));
        const bool clickedAgain = clickEventOnce(game, row.event);
        test.stopTaping();

        EXPECT_EQ(clickedAgain, row.exit == 0);
        EXPECT_EQ(cursor, tape(heldLongsword, static_cast<ItemId>(row.reward)));
        EXPECT_EQ(packs.size(), 1u);
        EXPECT_EQ(groundHeld.adjacentDeltas(), tape(1));
        EXPECT_EQ(rewards.adjacentDeltas(), tape(1));
        EXPECT_EQ(latch, tape(false, true));
        if (row.exit == 0)
            continue;

        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.exit, pMapTable->GetMapInfo(row.outside)));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, row.entry, pMapTable->GetMapInfo(row.map)));
        auto returnedRewards = tapes.custom([&row] { return itemsEverywhere(row.reward, row.reward); });
        test.startTaping();
        game.tick();
        EXPECT_FALSE(clickEventOnce(game, row.event));
        test.stopTaping();
        EXPECT_EQ(returnedRewards.size(), 1u);
    }
}

GAME_TEST(MM8RewardWitnesses, MapExchangesTakeOneInputAndKeepEveryItemWithFullPacksAndAHeldItem) {
    // Each map exchange takes one input item and hands its reward to the cursor, no item is lost or copied with every
    // pack full and an item held, and clicking a fixed exchange again without the input gives nothing.
    namespace rw = reward_witness_test;
    for (const rw::Exchange &row : rw::exchanges) {
        SCOPED_TRACE(fmt::format("{} {} {}", row.map, row.event, row.input));
        ASSERT_NO_FATAL_FAILURE(beginRewardWitness(game));
        ASSERT_NO_FATAL_FAILURE(fillRewardWitnessPacks({{row.input, 1}}));
        ASSERT_NO_FATAL_FAILURE(enterAtStartPoint(game, row.map));
        ASSERT_NO_FATAL_FAILURE(holdLongsword(game));
        auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto inputs = tapes.custom([&row] { return itemsEverywhere(row.lowest, row.highest); });
        auto held = tapes.custom([] { return itemsEverywhere(1, 1); });
        auto everything = tapes.custom([] { return itemsEverywhere(1, std::numeric_limits<int>::max()); });
        auto rewards = tapes.custom([&row] { return row.reward ? itemsEverywhere(row.reward, row.reward) : 0; });
        auto exactInputs = tapes.custom([&row] { return itemsEverywhere(row.input, row.input); });
        test.startTaping();
        game.tick();

        ASSERT_TRUE(clickEventOnce(game, row.event));
        if (row.reward)
            ASSERT_TRUE(clickEventOnce(game, row.event));
        test.stopTaping();

        EXPECT_EQ(held.size(), 1u);
        EXPECT_EQ(everything.size(), 1u);
        ASSERT_EQ(cursor.size(), 2u);
        EXPECT_EQ(cursor.front(), heldLongsword);
        if (row.reward) {
            EXPECT_EQ(cursor.back(), static_cast<ItemId>(row.reward));
            EXPECT_EQ(inputs.adjacentDeltas(), tape(-1));
            EXPECT_EQ(rewards.adjacentDeltas(), tape(1));
        } else {
            EXPECT_NE(cursor.back(), ITEM_NULL);
            EXPECT_EQ(exactInputs, cursor.back() == static_cast<ItemId>(row.input) ? tape(1) : tape(1, 0));
        }
    }
}

GAME_TEST(MM8RewardWitnesses, TopicItemRewardsGiveOnceWithFullPacksAndAHeldItem) {
    // Each NPC topic that gives items hands them out once through the cursor with every pack full and an item held,
    // takes exactly its reagents or price, and pressing the topic again gives nothing more.
    namespace rw = reward_witness_test;
    for (const rw::TopicReward &row : rw::topicRewards) {
        SCOPED_TRACE(fmt::format("npc {} event {}", row.npc, row.event));
        ASSERT_NO_FATAL_FAILURE(beginRewardWitness(game));
        NPCData &npc = pNPCStats->pNPCData[row.npc];
        if (row.questBit)
            pParty->_questBits.set(static_cast<QuestBit>(row.questBit));
        if (row.relocate)
            npc.house = static_cast<HouseId>(row.relocate);
        topicSlot(npc, row.slot) = row.event;
        if (row.price)
            pParty->SetGold(row.price, true);
        ASSERT_NO_FATAL_FAILURE(fillRewardWitnessPacks({{200, row.reagents[0]}, {205, row.reagents[1]}, {210, row.reagents[2]},
                                                        {row.prerequisite, row.prerequisite ? 1 : 0}}));
        ASSERT_NO_FATAL_FAILURE(rw::meetTopicNpc(game, row));
        ASSERT_NE(topicButton(row.slot), nullptr);
        ASSERT_NO_FATAL_FAILURE(holdLongsword(game));
        const int reagentCount = row.reagents[0] + row.reagents[1] + row.reagents[2];
        auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto held = tapes.custom([] { return itemsEverywhere(1, 1); });
        auto rewards = tapes.custom([&row] { return itemsEverywhere(row.reward, row.reward); });
        auto reagents = tapes.custom([] { return itemsEverywhere(200, 214); });
        auto gold = tapes.gold();
        auto topic = tapes.custom([&npc, &row] { return static_cast<int>(topicSlot(npc, row.slot)); });
        auto shown = tapes.custom([&npc, &row] {
            return topicButton(row.slot) != nullptr && static_cast<int>(topicSlot(npc, row.slot)) == row.event;
        });
        auto prerequisites = tapes.custom([&row] { return row.prerequisite ? itemsEverywhere(row.prerequisite, row.prerequisite) : 0; });
        std::optional<TestTape<bool>> latch;
        if (row.latch)
            latch.emplace(tapes.questBit(static_cast<QuestBit>(row.latch)));
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(pressTopic(game, row.slot));
        if (row.shownAfter)
            ASSERT_NO_FATAL_FAILURE(pressTopic(game, row.slot));
        test.stopTaping();

        EXPECT_EQ(cursor, tape(heldLongsword, static_cast<ItemId>(row.reward)));
        EXPECT_EQ(held.size(), 1u);
        EXPECT_EQ(rewards.adjacentDeltas(), tape(row.count));
        if (reagentCount)
            EXPECT_EQ(reagents.adjacentDeltas(), tape(-reagentCount));
        else
            EXPECT_EQ(reagents.size(), 1u);
        if (row.price)
            EXPECT_EQ(gold, tape(row.price, 0));
        else
            EXPECT_EQ(gold.size(), 1u);
        EXPECT_EQ(topic, row.replacement == row.event ? tape(row.event) : tape(row.event, row.replacement));
        EXPECT_EQ(shown, row.shownAfter ? tape(true) : tape(true, false));
        EXPECT_EQ(prerequisites.size(), 1u);
        if (latch)
            EXPECT_EQ(*latch, tape(false, true));
    }
}

GAME_TEST(MM8RewardWitnesses, TopicItemRewardsRefuseOneReagentOrOneGoldShort) {
    // A reagent topic one item short of any of its three reagent kinds, and a priced topic one gold short, answer with
    // their refusal and take nothing, give nothing and stay offered.
    namespace rw = reward_witness_test;
    struct Refusal { const rw::TopicReward *row; int shortKind; };
    std::vector<Refusal> refusals;
    for (const rw::TopicReward &row : rw::topicRewards) {
        if (row.reagents != std::array<int, 3>{})
            refusals.push_back({&row, static_cast<int>(refusals.size() % 3)});
        else if (row.price)
            refusals.push_back({&row, -1});
    }
    ASSERT_EQ(refusals.size(), 15u);
    for (const auto &[row, shortKind] : refusals) {
        SCOPED_TRACE(fmt::format("npc {} event {} short kind {}", row->npc, row->event, shortKind));
        ASSERT_NO_FATAL_FAILURE(beginRewardWitness(game));
        NPCData &npc = pNPCStats->pNPCData[row->npc];
        if (row->questBit)
            pParty->_questBits.set(static_cast<QuestBit>(row->questBit));
        topicSlot(npc, row->slot) = row->event;
        std::array<int, 3> carried = row->reagents;
        if (shortKind >= 0)
            --carried[shortKind];
        if (row->price)
            pParty->SetGold(row->price - 1, true);
        ASSERT_NO_FATAL_FAILURE(fillRewardWitnessPacks({{200, carried[0]}, {205, carried[1]}, {210, carried[2]}}));
        ASSERT_NO_FATAL_FAILURE(rw::meetTopicNpc(game, *row));
        ASSERT_NE(topicButton(row->slot), nullptr);
        const EvtInstruction &refusal = engine->_globalEventMap.instruction(row->event, shortKind >= 0 ? 6 + 3 * shortKind : 15);
        ASSERT_EQ(refusal.opcode, EVENT_ShowMessage);
        const std::string refusalText = pNPCTopics.at(refusal.data.text_id - 1).pText;
        auto rewards = tapes.custom([row] { return itemsEverywhere(row->reward, row->reward); });
        auto reagents = tapes.custom([] { return itemsHeld(200, 214); });
        auto gold = tapes.gold();
        auto topic = tapes.custom([&npc, row] { return static_cast<int>(topicSlot(npc, row->slot)); });
        auto shown = tapes.custom([row] { return topicButton(row->slot) != nullptr; });
        auto reply = tapes.custom([] { return current_npc_text; });
        auto latch = tapes.questBit(static_cast<QuestBit>(row->latch));
        std::optional<TestTape<bool>> quest;
        if (row->questBit)
            quest.emplace(tapes.questBit(static_cast<QuestBit>(row->questBit)));
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(pressTopic(game, row->slot));
        test.stopTaping();

        EXPECT_EQ(rewards.size(), 1u);
        EXPECT_EQ(reagents, tape(carried[0] + carried[1] + carried[2]));
        if (row->price)
            EXPECT_EQ(gold, tape(row->price - 1));
        else
            EXPECT_EQ(gold.size(), 1u);
        EXPECT_EQ(topic, tape(row->event));
        EXPECT_EQ(shown, tape(true));
        EXPECT_EQ(reply.back(), refusalText);
        if (shortKind >= 0) {
            const EvtInstruction &success = engine->_globalEventMap.instruction(row->event, 14);
            ASSERT_EQ(success.opcode, EVENT_ShowMessage);
            EXPECT_MISSES(reply, pNPCTopics.at(success.data.text_id - 1).pText);
        }
        EXPECT_EQ(latch, tape(false));
        if (quest)
            EXPECT_EQ(*quest, tape(true));
    }
}

GAME_TEST(MM8RewardWitnesses, CargoTopicOneGoldShortKeepsEveryQuestBit) {
    // A trade cargo seller who refused a party one gold short had already cleared a cargo quest bit, and when that bit
    // was the one that offered the cargo again the refusal withdrew the offer.
    namespace rw = reward_witness_test;
    struct CargoBits {
        int event;
        int cleared; // Quest bit the topic clears when pressed.
        int offered; // Quest bit that offers the topic even after a purchase withdrew it.
    };
    static constexpr std::array<CargoBits, 9> cargoBits = {{
        {250, 251, 252}, {252, 250, 250}, {254, 251, 251}, {256, 255, 255}, {258, 253, 253},
        {260, 254, 254}, {262, 267, 258}, {264, 265, 256}, {266, 266, 257},
    }};
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8CargoRefusal.setValue(true);
        reloadGlobalEvents();
    });
    for (bool fixed : {true, false}) {
        for (const rw::TopicReward &row : rw::topicRewards) {
            if (!row.price)
                continue;
            SCOPED_TRACE(fmt::format("fixed {} event {}", fixed, row.event));
            const auto bits = std::ranges::find(cargoBits, row.event, &CargoBits::event);
            ASSERT_NE(bits, cargoBits.end());
            test.prepareForNextTest();
            config.FixMM8CargoRefusal.setValue(fixed);
            reloadGlobalEvents();
            ASSERT_NO_FATAL_FAILURE(beginRewardWitness(game));
            NPCData &npc = pNPCStats->pNPCData[row.npc];
            topicSlot(npc, row.slot) = row.event;
            for (int bit : {bits->cleared, bits->offered, row.latch})
                pParty->_questBits.set(static_cast<QuestBit>(bit)); // Bought before, withdrawn and offered again.
            pParty->SetGold(row.price - 1, true);
            ASSERT_NO_FATAL_FAILURE(rw::meetTopicNpc(game, row));
            ASSERT_NE(topicButton(row.slot), nullptr);
            const EvtInstruction &refusal = engine->_globalEventMap.instruction(row.event, 15);
            ASSERT_EQ(refusal.opcode, EVENT_ShowMessage);
            const std::string refusalText = pNPCTopics.at(refusal.data.text_id - 1).pText;
            auto gold = tapes.gold();
            auto cargo = tapes.custom([&row] { return itemsEverywhere(row.reward, row.reward); });
            auto cleared = tapes.questBit(static_cast<QuestBit>(bits->cleared));
            auto offered = tapes.questBit(static_cast<QuestBit>(bits->offered));
            auto withdrawn = tapes.questBit(static_cast<QuestBit>(row.latch));
            auto shown = tapes.custom([&row] { return topicButton(row.slot) != nullptr; });
            auto reply = tapes.custom([] { return current_npc_text; });
            test.startTaping();
            game.tick();

            ASSERT_NO_FATAL_FAILURE(pressTopic(game, row.slot));
            test.stopTaping();

            EXPECT_EQ(gold, tape(row.price - 1));
            EXPECT_EQ(cargo, tape(0));
            EXPECT_EQ(reply.back(), refusalText);
            EXPECT_EQ(withdrawn, tape(true));
            EXPECT_EQ(cleared, fixed ? tape(true) : tape(true, false));
            const bool keepsOffer = fixed || bits->offered != bits->cleared;
            EXPECT_EQ(offered, keepsOffer ? tape(true) : tape(true, false));
            EXPECT_EQ(shown, keepsOffer ? tape(true) : tape(true, false));
        }
    }
}

GAME_TEST(MM8RewardWitnesses, CargoPurchasesClearTheBitThatReopensTheOffer) {
    // Four cargo purchases cleared the wrong quest bit and left their offers open.
    namespace rw = reward_witness_test;
    struct CargoBits {
        int event;
        QuestBit reopened;
        QuestBit previouslyCleared;
    };
    constexpr std::array<CargoBits, 4> cargoBits = {{
        {250, static_cast<QuestBit>(252), static_cast<QuestBit>(251)},
        {262, static_cast<QuestBit>(258), static_cast<QuestBit>(267)},
        {264, static_cast<QuestBit>(256), static_cast<QuestBit>(265)},
        {266, static_cast<QuestBit>(257), static_cast<QuestBit>(266)},
    }};
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    for (const CargoBits &bits : cargoBits) {
        SCOPED_TRACE(bits.event);
        const auto row = std::ranges::find(rw::topicRewards, bits.event, &rw::TopicReward::event);
        ASSERT_NE(row, rw::topicRewards.end());
        const QuestBit bought = static_cast<QuestBit>(250 + row->reward - 643);
        const QuestBit withdrawn = static_cast<QuestBit>(row->latch);
        pParty->_questBits.reset(bought);
        pParty->_questBits.set(withdrawn);
        pParty->_questBits.set(bits.reopened);
        pParty->_questBits.set(bits.previouslyCleared);
        pParty->SetGold(row->price, true);
        ASSERT_NO_FATAL_FAILURE(rw::meetTopicNpc(game, *row));

        auto reopened = tapes.questBit(bits.reopened);
        auto previouslyCleared = tapes.questBit(bits.previouslyCleared);
        auto purchase = tapes.questBit(bought);
        auto offerWithdrawn = tapes.questBit(withdrawn);
        auto offered = tapes.custom([slot = row->slot] { return topicButton(slot) != nullptr; });
        auto items = tapes.totalItemCount(static_cast<ItemId>(row->reward));
        auto gold = tapes.gold();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(pressTopic(game, row->slot));
        test.stopTaping();

        EXPECT_EQ(reopened, tape(true, false));
        EXPECT_EQ(previouslyCleared, tape(true));
        EXPECT_EQ(purchase, tape(false, true));
        EXPECT_EQ(offerWithdrawn, tape(true));
        EXPECT_EQ(offered, tape(true, false));
        EXPECT_EQ(items, tape(0, 1));
        EXPECT_EQ(gold, tape(row->price, 0));
    }
}
