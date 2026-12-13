#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM8EvtRules.h"
#include "Engine/GameTitle.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/ItemTable.h"

#include "Core/Time/Time.h"

#include "Library/Random/SequentialRandomEngine.h"

#include "Library/Binary/BinarySerialization.h"
#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Streams/MemoryInputStream.h"

static void forEachInstruction(const Blob &script, const std::function<void(const EvtInstruction &)> &callback) {
    const auto *pos = static_cast<const uint8_t *>(script.data());
    const uint8_t *const end = pos + script.size();
    while (pos < end) {
        size_t size = *pos + 1;
        MemoryInputStream stream(pos + 1, size - 1);
        (void) fromStream<uint16_t>(stream);
        callback(EvtInstruction::parse(stream, size, GameTitle::MM8));
        pos += size;
    }
}

static Actor makeActor(unsigned int group, MonsterId monsterId, int uniqueNameIndex, AIState aiState) {
    Actor result;
    result.group = group;
    result.monsterInfo.id = monsterId;
    result.uniqueNameIndex = uniqueNameIndex;
    result.aiState = aiState;
    return result;
}

static MM8MemberItems makeMember(std::vector<ItemId> inventory, std::initializer_list<std::pair<ItemSlot, MM8EquippedItem>> equipped) {
    MM8MemberItems result;
    result.inventory = std::move(inventory);
    for (const auto &[slot, item] : equipped)
        result.equipped[slot] = item;
    return result;
}

UNIT_TEST(MM8EvtRules, DecorationEventsMapPiecewise) {
    // MM8 keeps a decoration's event in a byte, with events 268 to 289 and 531 to 570 packed next to each other.
    EXPECT_EQ(mm8EncodeDecorationEvent(268), 0);
    EXPECT_EQ(mm8EncodeDecorationEvent(289), 21);
    EXPECT_EQ(mm8EncodeDecorationEvent(531), 23);
    EXPECT_EQ(mm8EncodeDecorationEvent(570), 62);
    for (int eventId : {0, 267, 290, 530, 571})
        EXPECT_THROW((void) mm8EncodeDecorationEvent(eventId), Exception) << eventId;

    EXPECT_EQ(mm8DecodeDecorationEvent(0), 268);
    EXPECT_EQ(mm8DecodeDecorationEvent(21), 289);
    EXPECT_EQ(mm8DecodeDecorationEvent(23), 531);
    EXPECT_EQ(mm8DecodeDecorationEvent(62), 570);
    for (int state : {-1, 22, 63, 255})
        EXPECT_THROW((void) mm8DecodeDecorationEvent(state), Exception) << state;

    for (int state = 0; state <= 62; state++)
        if (state != 22)
            EXPECT_EQ(mm8EncodeDecorationEvent(mm8DecodeDecorationEvent(state)), state);
}

UNIT_TEST(MM8EvtRules, DecorationsStartOnTheirOwnEvents) {
    // MM8 took its interactive decorations and their first global events from MM7's decoration rows.
    for (int row = 0; row < 300; row++)
        EXPECT_EQ(mm8IsInteractiveDecoration(static_cast<DecorationId>(row)), (row >= 192 && row <= 216) || row == 227) << row;

    SequentialRandomEngine rng;
    const auto eventsOf = [&](int row) {
        std::set<int> result;
        for (int roll = 0; roll < 16; roll++)
            result.insert(mm8DecorationGlobalEvent(static_cast<DecorationId>(row), rng));
        return result;
    };
    EXPECT_EQ(eventsOf(192), std::set<int>({282}));
    EXPECT_EQ(eventsOf(193), std::set<int>({285}));
    EXPECT_EQ(eventsOf(194), std::set<int>({276, 277, 278, 279, 280}));
    EXPECT_EQ(eventsOf(198), std::set<int>({289}));
    EXPECT_EQ(eventsOf(199), std::set<int>({268, 269, 270, 271, 272, 273, 274, 275}));
    EXPECT_EQ(eventsOf(227), eventsOf(199));
    EXPECT_EQ(eventsOf(201), std::set<int>({543, 544, 545, 546, 547, 548, 549}));
    EXPECT_EQ(eventsOf(204), std::set<int>({564, 565, 566, 567, 568, 569, 570}));
    EXPECT_EQ(eventsOf(205), std::set<int>({531}));
    EXPECT_EQ(eventsOf(216), std::set<int>({542}));
    EXPECT_EQ(eventsOf(217), std::set<int>({0}));
    for (int row = 0; row < 300; row++)
        if (mm8IsInteractiveDecoration(static_cast<DecorationId>(row)))
            for (int eventId : eventsOf(row))
                EXPECT_EQ(mm8DecodeDecorationEvent(mm8EncodeDecorationEvent(eventId)), eventId) << row;
}

UNIT_TEST(MM8EvtRules, OwnedChangeEventTargetsFitADecoration) {
    // Every ChangeEvent target in MM8's scripts is a global event that a decoration's byte can hold.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const EvtProgram global = EvtProgram::load(data->textData("global.evt"), GameTitle::MM8);
    std::set<int> targets;
    int hides = 0;
    for (const std::string &name : data->textNames(".evt")) {
        SCOPED_TRACE(name);
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode != EVENT_ChangeEvent)
                return;
            if (ir.data.event_id == 0) {
                hides++;
                return;
            }
            targets.insert(ir.data.event_id);
            EXPECT_EQ(mm8DecodeDecorationEvent(mm8EncodeDecorationEvent(ir.data.event_id)), ir.data.event_id);
            EXPECT_TRUE(global.hasEvent(ir.data.event_id)) << ir.data.event_id;
        });
    }
    EXPECT_EQ(targets, std::set<int>({268, 276, 284, 288}));
    EXPECT_EQ(hides, 7);
}

UNIT_TEST(MM8EvtRules, SummonItemCodes) {
    // MM8's SummonItem takes an item id, or above 1000 a random item of a kind at the level in the thousands.
    EXPECT_EQ(mm8DecodeSummonItem(35).itemId, static_cast<ItemId>(35));
    EXPECT_FALSE(mm8DecodeSummonItem(35).randomLevel);
    EXPECT_EQ(mm8DecodeSummonItem(802).itemId, ITEM_LAST_TABLE_ROW);

    const MM8SummonedItem ring = mm8DecodeSummonItem(2138);
    EXPECT_EQ(ring.itemId, static_cast<ItemId>(138));
    EXPECT_EQ(ring.randomLevel, ITEM_TREASURE_LEVEL_2);
    EXPECT_EQ(mm8DecodeSummonItem(1001).randomLevel, ITEM_TREASURE_LEVEL_1);
    EXPECT_EQ(mm8DecodeSummonItem(6802).randomLevel, ITEM_TREASURE_LEVEL_6);

    for (int code : {0, -5, 803, 1000, 2000, 7001})
        EXPECT_THROW((void) mm8DecodeSummonItem(code), Exception) << code;
}

UNIT_TEST(MM8EvtRules, OwnedSummonItemCodesNameItems) {
    // Every SummonItem in MM8's scripts names an item of MM8's table, and only four of them roll a random item.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<ItemTable> items = std::make_unique<ItemTable>();
    items->loadTables(GameTitle::MM8, data->textData("potion.txt"), data->textData("potnotes.txt"), data->textData("stditems.txt"),
                      data->textData("spcitems.txt"), data->textData("items.txt"), data->textData("rnditems.txt"));

    int plain = 0;
    std::set<int> random;
    for (const std::string &name : data->textNames(".evt")) {
        SCOPED_TRACE(name);
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode != EVENT_SummonItem)
                return;
            const MM8SummonedItem item = mm8DecodeSummonItem(ir.data.summon_item_descr.item);
            EXPECT_FALSE(items->items[item.itemId].name.empty()) << ir.data.summon_item_descr.item;
            if (item.randomLevel) {
                EXPECT_EQ(item.randomLevel, ITEM_TREASURE_LEVEL_2);
                random.insert(ir.data.summon_item_descr.item);
            } else {
                plain++;
            }
        });
    }
    EXPECT_EQ(plain, 43);
    EXPECT_EQ(random, std::set<int>({2138, 2139, 2140, 2141}));
}

UNIT_TEST(MM8EvtRules, InputStringFoldsOnlyAsciiCase) {
    // MM8 compares the typed answer with _stricmp in the C locale, so case folds for ASCII only and spaces count.
    EXPECT_TRUE(mm8InputStringMatches("JBard", "jbard", "other"));
    EXPECT_TRUE(mm8InputStringMatches("Other", "jbard", "oTHER"));
    EXPECT_FALSE(mm8InputStringMatches("jbard ", "jbard", "other"));
    EXPECT_FALSE(mm8InputStringMatches(" jbard", "jbard", "other"));
    EXPECT_FALSE(mm8InputStringMatches("jbar", "jbard", "other"));
    EXPECT_FALSE(mm8InputStringMatches("\xC0", "\xE0", "\xE0"));
    EXPECT_TRUE(mm8InputStringMatches("", "", "other"));
}

UNIT_TEST(MM8EvtRules, LightGroupToggle) {
    // MM8's ToggleIndoorLight switches every light whose group matches, and leaves their other attributes alone.
    std::vector<BLVLight> lights(4);
    lights[0].group = 2;
    lights[1].group = 3;
    lights[2].group = 2;
    lights[2].uAtributes = 0x10;
    lights[3].group = 0;

    mm8ToggleIndoorLightGroup(lights, 2, false);
    EXPECT_EQ(lights[0].uAtributes, 0x8);
    EXPECT_EQ(lights[1].uAtributes, 0);
    EXPECT_EQ(lights[2].uAtributes, 0x18);
    EXPECT_EQ(lights[3].uAtributes, 0);

    mm8ToggleIndoorLightGroup(lights, -1, false);
    EXPECT_EQ(lights[3].uAtributes, 0);

    mm8ToggleIndoorLightGroup(lights, 2, true);
    EXPECT_EQ(lights[0].uAtributes, 0);
    EXPECT_EQ(lights[2].uAtributes, 0x10);
}

UNIT_TEST(MM8EvtRules, OwnedLightGroupsExist) {
    // MM8's scripts switch light groups of their own maps, except d10's groups 14 to 16, which no light belongs to.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::set<std::pair<std::string, int>> switched;
    std::set<std::pair<std::string, int>> empty;
    for (const std::string &name : data->textNames(".evt")) {
        std::set<int> groups;
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode == EVENT_ToggleIndoorLight)
                groups.insert(ir.data.light_descr.light_id);
        });
        if (groups.empty())
            continue;

        IndoorLocation_MM8 location;
        deserialize(data->gamesData(name.substr(0, name.size() - 3) + "blv"), &location);
        for (int group : groups) {
            switched.insert({name, group});
            if (!std::ranges::contains(location.lightGroups, group))
                empty.insert({name, group});
        }
    }
    EXPECT_EQ(switched.size(), 12);
    const std::set<std::pair<std::string, int>> expected = {{"d10.evt", 14}, {"d10.evt", 15}, {"d10.evt", 16}};
    EXPECT_EQ(empty, expected);
}

UNIT_TEST(MM8EvtRules, StopAnimationReadsTheLowByte) {
    // MM8's StopAnimation takes the low byte of its operand and stops the first door with that id.
    std::vector<BLVDoor> doors(3);
    doors[0].doorId = 7;
    doors[1].doorId = 0x6E;
    doors[2].doorId = 0x6E;

    EXPECT_EQ(mm8DoorToStop(doors, 0x6E), 1);
    EXPECT_EQ(mm8DoorToStop(doors, 0x16E), 1);
    EXPECT_EQ(mm8DoorToStop(doors, 7), 0);
    EXPECT_EQ(mm8DoorToStop(doors, 8), std::nullopt);
}

UNIT_TEST(MM8EvtRules, KillCheckCountsInvisibleActors) {
    // MM8's kill check counts disabled actors as dead only when asked to, and selects actors by unique name too.
    std::deque<Actor> actors;
    actors.push_back(makeActor(1, static_cast<MonsterId>(5), 8, Dead));
    actors.push_back(makeActor(1, static_cast<MonsterId>(5), 8, Disabled));
    actors.push_back(makeActor(2, static_cast<MonsterId>(6), 9, Standing));
    actors.push_back(makeActor(2, static_cast<MonsterId>(6), 0, Summoned));

    for (bool invisibleAsDead : {false, true}) {
        SCOPED_TRACE(invisibleAsDead);
        EXPECT_EQ(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 1, 0, invisibleAsDead), invisibleAsDead);
        EXPECT_EQ(mm8IsActorKilled(actors, false, KILL_CHECK_MONSTERID, 5, 2, invisibleAsDead), invisibleAsDead);
        EXPECT_EQ(mm8IsActorKilled(actors, false, KILL_CHECK_UNIQUE_NAME, 8, 0, invisibleAsDead), invisibleAsDead);
        EXPECT_EQ(mm8IsActorKilled(actors, false, KILL_CHECK_ACTORID, 1, 0, invisibleAsDead), invisibleAsDead);
        EXPECT_EQ(mm8IsActorKilled(actors, false, KILL_CHECK_ANY, 0, 3, invisibleAsDead), invisibleAsDead);
    }

    EXPECT_TRUE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 1, 1, false));
    EXPECT_FALSE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 2, 0, true));
    EXPECT_TRUE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 2, 1, true));
    EXPECT_TRUE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 3, 0, true));
    EXPECT_FALSE(mm8IsActorKilled(actors, false, static_cast<ActorKillCheckPolicy>(5), 0, 0, true));
    EXPECT_THROW((void) mm8IsActorKilled(actors, false, KILL_CHECK_ACTORID, 4, 0, true), Exception);
}

UNIT_TEST(MM8EvtRules, KillCheckFollowsAlertStatusAndStone) {
    // Only actors whose alert flag matches the map count, and a stoned actor is dead whatever its AI state.
    std::deque<Actor> actors;
    actors.push_back(makeActor(1, MONSTER_INVALID, 0, Standing));
    actors.push_back(makeActor(1, MONSTER_INVALID, 0, Dead));
    actors[1].attributes |= ACTOR_UNKNOW7;

    EXPECT_FALSE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 1, 0, true));
    EXPECT_TRUE(mm8IsActorKilled(actors, true, KILL_CHECK_GROUPID, 1, 0, true));
    EXPECT_TRUE(mm8IsActorKilled(actors, true, KILL_CHECK_ACTORID, 0, 0, true));
    EXPECT_FALSE(mm8IsActorKilled(actors, true, KILL_CHECK_ACTORID, 0, 1, true));

    actors[0].buffs[ACTOR_BUFF_STONED].expireTime = Time::fromTicks(1);
    EXPECT_TRUE(mm8IsActorKilled(actors, false, KILL_CHECK_GROUPID, 1, 0, false));
}

UNIT_TEST(MM8EvtRules, OwnedKillChecksUseKnownPolicies) {
    // MM8's scripts select actors by group, monster and unique name, and the unique name policy is MM8's own.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::set<int> policies;
    int invisibleAsDead = 0;
    for (const std::string &name : data->textNames(".evt")) {
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode != EVENT_IsActorKilled && ir.opcode != EVENT_CanShowTopic_IsActorKilled)
                return;
            policies.insert(std::to_underlying(ir.data.actor_descr.policy));
            invisibleAsDead += ir.data.actor_descr.invisible_as_dead;
        });
    }
    EXPECT_EQ(policies, std::set<int>({1, 2, 4}));
    EXPECT_EQ(invisibleAsDead, 11);
}

UNIT_TEST(MM8EvtRules, CheckItemsCountMatchesEquipmentByFirstId) {
    // MM8's CheckItemsCount counts carried items by range but an equipped one only when it is the range's first item.
    std::vector<MM8MemberItems> members;
    members.push_back(makeMember({static_cast<ItemId>(200), static_cast<ItemId>(300), static_cast<ItemId>(204)},
                                 {{ITEM_SLOT_RING1, {static_cast<ItemId>(200), false}},
                                  {ITEM_SLOT_RING2, {static_cast<ItemId>(201), false}},
                                  {ITEM_SLOT_RING3, {static_cast<ItemId>(200), true}}}));
    members.push_back(makeMember({static_cast<ItemId>(202)}, {}));

    EXPECT_EQ(mm8CountEventItems(ITEM_NULL, members, 200, 204), 4);
    EXPECT_EQ(mm8CountEventItems(static_cast<ItemId>(203), members, 200, 204), 5);
    EXPECT_EQ(mm8CountEventItems(static_cast<ItemId>(203), members, 201, 204), 4);
    EXPECT_EQ(mm8CountEventItems(ITEM_NULL, members, 204, 200), 0);
    EXPECT_EQ(mm8CountEventItems(ITEM_NULL, {}, 200, 204), 0);
}

UNIT_TEST(MM8EvtRules, FixedItemCountIncludesBrokenEquipmentButRetainsTheNativeFirstIdComparison) {
    const std::vector<MM8MemberItems> members = {
        makeMember({static_cast<ItemId>(200), static_cast<ItemId>(204)},
                   {{ITEM_SLOT_RING1, {static_cast<ItemId>(200), true}},
                    {ITEM_SLOT_RING2, {static_cast<ItemId>(201), false}},
                    {ITEM_SLOT_RING3, {ITEM_NULL, false}}})};
    EXPECT_EQ(mm8CountEventItems(static_cast<ItemId>(203), members, 200, 204, false), 3);
    EXPECT_EQ(mm8CountEventItems(static_cast<ItemId>(203), members, 200, 204, true), 4);
    EXPECT_EQ(mm8CountEventItems(ITEM_NULL, members, 201, 204, true), 2);
    EXPECT_EQ(mm8CountEventItems(ITEM_NULL, members, 204, 200, true), 0);
}

UNIT_TEST(MM8EvtRules, RemoveItemsTakesInScanOrder) {
    // RemoveItems takes the held item, then each member's backpack and unbroken equipment, and stops at the count.
    std::vector<MM8MemberItems> members;
    members.push_back(makeMember({static_cast<ItemId>(300), static_cast<ItemId>(201)},
                                 {{ITEM_SLOT_AMULET, {static_cast<ItemId>(203), true}},
                                  {ITEM_SLOT_RING1, {static_cast<ItemId>(202), false}}}));
    members.push_back(makeMember({static_cast<ItemId>(204)}, {}));

    const std::vector<MM8ItemLocation> all = {
        {.member = -1},
        {.member = 0, .inventoryIndex = 1},
        {.member = 0, .slot = ITEM_SLOT_RING1},
        {.member = 1, .inventoryIndex = 0},
    };
    EXPECT_EQ(mm8EventItemsToRemove(static_cast<ItemId>(200), members, 200, 204, 9), all);
    EXPECT_EQ(mm8EventItemsToRemove(static_cast<ItemId>(200), members, 200, 204, 2), std::vector<MM8ItemLocation>(all.begin(), all.begin() + 2));
    EXPECT_EQ(mm8EventItemsToRemove(static_cast<ItemId>(200), members, 200, 204, 1), std::vector<MM8ItemLocation>(all.begin(), all.begin() + 1));
    EXPECT_TRUE(mm8EventItemsToRemove(static_cast<ItemId>(200), members, 200, 204, 0).empty());
    EXPECT_TRUE(mm8EventItemsToRemove(static_cast<ItemId>(200), members, 200, 204, -1).empty());
    EXPECT_EQ(mm8EventItemsToRemove(ITEM_NULL, members, 202, 202, 5), std::vector<MM8ItemLocation>({{.member = 0, .slot = ITEM_SLOT_RING1}}));
}

UNIT_TEST(MM8EvtRules, OwnedItemRangesNeverReachEquipment) {
    // MM8's scripts count and remove only reagents and potions, so the equipment rule never decides a shipped check.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<ItemTable> items = std::make_unique<ItemTable>();
    items->loadTables(GameTitle::MM8, data->textData("potion.txt"), data->textData("potnotes.txt"), data->textData("stditems.txt"),
                      data->textData("spcitems.txt"), data->textData("items.txt"), data->textData("rnditems.txt"));

    int records = 0;
    for (const std::string &name : data->textNames(".evt")) {
        SCOPED_TRACE(name);
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode != EVENT_CheckItemsCount && ir.opcode != EVENT_RemoveItems)
                return;
            records++;
            EXPECT_LE(ir.data.items_count_descr.min_item, ir.data.items_count_descr.max_item);
            EXPECT_GE(ir.data.items_count_descr.count, 1);
            for (int id = ir.data.items_count_descr.min_item; id <= ir.data.items_count_descr.max_item; id++) {
                const ItemType type = items->items[static_cast<ItemId>(id)].type;
                EXPECT_TRUE(type == ITEM_TYPE_REAGENT || type == ITEM_TYPE_POTION) << id;
            }
        });
    }
    EXPECT_EQ(records, 40);
}

UNIT_TEST(MM8EvtRules, BountyRangeIsUnsigned) {
    // MM8 compares the collected bounty total with the range as unsigned numbers, bounds included.
    EXPECT_TRUE(mm8IsTotalBountyInRange(10000, 10000, 29999));
    EXPECT_TRUE(mm8IsTotalBountyInRange(29999, 10000, 29999));
    EXPECT_FALSE(mm8IsTotalBountyInRange(30000, 10000, 29999));
    EXPECT_FALSE(mm8IsTotalBountyInRange(9999, 10000, 29999));
    EXPECT_FALSE(mm8IsTotalBountyInRange(5, -1, 10));
    EXPECT_TRUE(mm8IsTotalBountyInRange(-5, 0, -1));
}

UNIT_TEST(MM8EvtRules, RosterIndexesAndRecruiting) {
    // MM8 recruits into the first free slot. Turn-based mode or a full party refuse before a duplicate is noticed.
    EXPECT_EQ(mm8RosterIndex(0), 0);
    EXPECT_EQ(mm8RosterIndex(49), 49);
    EXPECT_THROW((void) mm8RosterIndex(50), Exception);
    EXPECT_THROW((void) mm8RosterIndex(-1), Exception);

    const std::array<int, 5> three = {0, 34, 4, -1, -1};
    EXPECT_TRUE(mm8IsRosterCharacterInParty(34, three));
    EXPECT_FALSE(mm8IsRosterCharacterInParty(2, three));

    const MM8Recruit joined = mm8RecruitToParty(2, three, false);
    EXPECT_EQ(joined.outcome, MM8_RECRUIT_JOINED);
    EXPECT_EQ(joined.slot, 3);
    EXPECT_EQ(mm8RecruitToParty(34, three, false).outcome, MM8_RECRUIT_ALREADY_IN_PARTY);
    EXPECT_EQ(mm8RecruitToParty(2, three, true).outcome, MM8_RECRUIT_REFUSED);

    const std::array<int, 5> five = {0, 34, 4, 7, 8};
    EXPECT_EQ(mm8RecruitToParty(2, five, false).outcome, MM8_RECRUIT_REFUSED);
    EXPECT_EQ(mm8RecruitToParty(34, five, false).outcome, MM8_RECRUIT_REFUSED);
}

UNIT_TEST(MM8EvtRules, OwnedRosterReferencesAreRosterIndexes) {
    // Every roster index MM8's scripts check with IsNPCInParty or the "Players" variable is inside the roster.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::set<int> rosterIndexes;
    int players = 0;
    for (const std::string &name : data->textNames(".evt")) {
        SCOPED_TRACE(name);
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode == EVENT_IsNPCInParty) {
                rosterIndexes.insert(mm8RosterIndex(ir.data.roster_id));
            } else if ((ir.opcode == EVENT_Compare || ir.opcode == EVENT_OnCanShowDialogItemCmp || ir.opcode == EVENT_Add ||
                        ir.opcode == EVENT_Subtract || ir.opcode == EVENT_Set) && ir.data.variable_descr.type == VAR_MM8_Players) {
                EXPECT_TRUE(ir.opcode == EVENT_Compare || ir.opcode == EVENT_OnCanShowDialogItemCmp);
                rosterIndexes.insert(mm8RosterIndex(ir.data.variable_descr.value));
                players++;
            }
        });
    }
    EXPECT_EQ(rosterIndexes, std::set<int>({2, 4, 34}));
    EXPECT_EQ(players, 8);
}

UNIT_TEST(MM8EvtRules, OwnedBountyRangesAreOrdered) {
    // MM8's bounty checks use non-negative ordered ranges, so the unsigned comparison agrees with a signed one.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    int records = 0;
    for (const std::string &name : data->textNames(".evt")) {
        forEachInstruction(data->textData(name), [&](const EvtInstruction &ir) {
            if (ir.opcode != EVENT_IsTotalBountyHuntingAwardInRange)
                return;
            records++;
            EXPECT_GE(ir.data.gold_range_descr.min, 0);
            EXPECT_LE(ir.data.gold_range_descr.min, ir.data.gold_range_descr.max);
        });
    }
    EXPECT_EQ(records, 3);
}
