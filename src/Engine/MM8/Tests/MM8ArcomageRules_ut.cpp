#include <string>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8ArcomageRules, ReadsElevenNativeRowsAndRejectsMalformedConditions) {
    std::string bytes(11 * 24, '\0');
    for (int row = 0; row < 11; ++row) {
        bytes[row * 24] = 30 + row;
        bytes[row * 24 + 2] = 100;
        bytes[row * 24 + 4] = 15;
        bytes[row * 24 + 20] = row % 3;
    }
    const auto exe = [&] {
        return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, 0x4F4D60,
                                               Blob::fromString(bytes), bytes.size()));
    };
    const auto conditions = mm8::decodeArcomageConditions(exe());
    EXPECT_EQ(conditions.front().max_tower, 30);
    EXPECT_EQ(conditions.back().max_tower, 40);
    EXPECT_EQ(conditions.back().mastery_lvl, 1);
    EXPECT_FALSE(mm8::isArcomageTavern(static_cast<HouseId>(106)));
    EXPECT_TRUE(mm8::isArcomageTavern(static_cast<HouseId>(107)));
    EXPECT_TRUE(mm8::isArcomageTavern(static_cast<HouseId>(117)));
    EXPECT_FALSE(mm8::isArcomageTavern(static_cast<HouseId>(118)));
    bytes[20] = 3;
    EXPECT_THROW((void) mm8::decodeArcomageConditions(exe()), Exception);
    bytes[20] = 0;
    bytes[4] = 30; // Starting at the victory threshold is not a valid game.
    EXPECT_THROW((void) mm8::decodeArcomageConditions(exe()), Exception);
}

UNIT_TEST(MM8ArcomageRules, OwnedSettingsAndOriginalQuestLockedReward) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto conditions = mm8::decodeArcomageConditions(mm8::Executable(data->read("mm8-rel.exe")));
    for (const auto &row : conditions) {
        EXPECT_GT(row.max_tower, row.tower_height);
        EXPECT_GT(row.max_resources, row.bricks_amount);
    }
    const EvtProgram events = EvtProgram::load(data->textData("out02.evt"), GameTitle::MM8);
    EXPECT_TRUE(mm8::isArcomageRewardChest(2, 18, events));
    EXPECT_FALSE(mm8::isArcomageRewardChest(1, 18, events));
    EXPECT_FALSE(mm8::isArcomageRewardChest(2, 17, events));
    EXPECT_FALSE(mm8::isArcomageRewardChest(2, 18, EvtProgram()));
    const auto &reward = events.instruction(99, 1);
    EXPECT_EQ(reward.data.variable_descr.type, VAR_Award);
    EXPECT_EQ(reward.data.variable_descr.value, mm8::kArcomageChampionAward);
    const EvtProgram global = EvtProgram::load(data->textData("global.evt"), GameTitle::MM8);
    EXPECT_EQ(global.instruction(597, 0).data.variable_descr.type, VAR_QBits_QuestsDone);
    EXPECT_EQ(global.instruction(597, 0).data.variable_descr.value, mm8::kArcomageChampionQuest);
    EXPECT_EQ(global.instruction(597, 12).data.variable_descr.value, mm8::kArcomageRewardQuest);
    EXPECT_EQ(global.instruction(597, 13).data.variable_descr.value, mm8::kArcomageChampionAward);
}

UNIT_TEST(MM8ArcomageRules, RewardSlotIsUnusedByNativeEvents) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    // Three in-range placeholders allow the collection's identities to coexist without replacing native items.
    const std::string items(data->textData("items.txt").string_view());
    for (int item = 797; item <= 799; ++item)
        EXPECT_NE(items.find(std::to_string(item) + "\tnull\t"), std::string::npos);
    const auto isRingSlot = [](int item) { return item >= 797 && item <= 799; };
    for (const auto &name : data->textNames(".evt")) {
        SCOPED_TRACE(name);
        auto events = EvtProgram::load(data->textData(name), GameTitle::MM8);
        for (EvtOpcode opcode : {EVENT_Compare, EVENT_Set, EVENT_Add, EVENT_Subtract})
            for (const auto &trigger : events.enumerateTriggers(opcode)) {
                const auto &instruction = events.instruction(trigger.eventId, trigger.eventStep);
                if (instruction.data.variable_descr.type == VAR_PlayerItemInHands)
                    EXPECT_FALSE(isRingSlot(instruction.data.variable_descr.value));
            }
        for (const auto &trigger : events.enumerateTriggers(EVENT_GiveItem))
            EXPECT_FALSE(isRingSlot(static_cast<int>(events.instruction(trigger.eventId, trigger.eventStep).data.give_item_descr.item_id)));
        for (EvtOpcode opcode : {EVENT_NPCSetItem, EVENT_SetActorItem})
            for (const auto &trigger : events.enumerateTriggers(opcode))
                EXPECT_FALSE(isRingSlot(static_cast<int>(events.instruction(trigger.eventId, trigger.eventStep).data.npc_item_descr.item)));
        for (const auto &trigger : events.enumerateTriggers(EVENT_SummonItem))
            EXPECT_FALSE(isRingSlot(events.instruction(trigger.eventId, trigger.eventStep).data.summon_item_descr.item));
    }
}
