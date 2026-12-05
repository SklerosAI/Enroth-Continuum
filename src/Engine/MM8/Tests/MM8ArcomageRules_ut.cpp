#include <algorithm>
#include <array>
#include <set>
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

UNIT_TEST(MM8ArcomageRules, ReadsCompleteNativeCardSetAndRejectsWrongAtlasSlots) {
    std::string bytes(102 * 108, '\0');
    const auto putWord = [&](size_t offset, int value) {
        for (int byte = 0; byte < 4; ++byte)
            bytes[offset + byte] = static_cast<char>(static_cast<unsigned>(value) >> (8 * byte));
    };
    for (int index = 0; index < 102; ++index) {
        const size_t start = index * 108;
        bytes[start] = 'C';
        putWord(start + 32, 40 * (index / 34) + index % 34);
        bytes[start + 36] = 1 + index / 34;
        bytes[start + 43] = 1;
        putWord(start + 44, 1);
    }
    bytes[54] = -7; // Primary player gems.
    bytes[95] = -9; // Secondary enemy wall.
    const auto decode = [&] {
        return mm8::decodeArcomageCards(mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, 0x4F2228,
                                                                        Blob::fromString(bytes), bytes.size())));
    };
    const auto cards = decode();
    EXPECT_EQ(cards.size(), 102);
    EXPECT_EQ(cards[34].slot, 40);
    EXPECT_EQ(cards[68].slot, 80);
    EXPECT_EQ(cards.back().slot, 113);
    EXPECT_EQ(cards.front().to_player_gems, -7);
    EXPECT_EQ(cards.front().to_enemy_wall2, -9);
    bytes[43] = 2;
    EXPECT_THROW((void)decode(), Exception);
    bytes[43] = 1;
    putWord(44, 21);
    EXPECT_THROW((void)decode(), Exception);
    putWord(44, 25); // MM8's additional tower-versus-enemy-wall comparison.
    EXPECT_EQ(decode().front().compare_param, CHECK_TOWER_GREATER_THAN_ENEMY_WALL);
    putWord(44, 24); // The unused intervening discriminators remain refused.
    EXPECT_THROW((void)decode(), Exception);
    putWord(44, 26);
    EXPECT_THROW((void)decode(), Exception);
    putWord(44, 1);
    putWord(32, 34); // The white unused region after each resource's 34 actual cards.
    EXPECT_THROW((void)decode(), Exception);
    putWord(32, 40); // Mismatched resource and a duplicate slot.
    EXPECT_THROW((void)decode(), Exception);
    putWord(32, 0);
    putWord(108 + 32, 0);
    EXPECT_THROW((void)decode(), Exception);
}

UNIT_TEST(MM8ArcomageRules, NativeMasterDeckIncludesEveryAddedCardAndOriginalDuplicates) {
    const auto deck = mm8::arcomageDeck();
    EXPECT_EQ(deck.size(), 123);
    EXPECT_EQ((std::array{deck[0], deck[1], deck[2], deck[3], deck[4], deck[5]}), (std::array{0, 1, 2, 2, 3, 3}));
    const std::set<int> unique(deck.begin(), deck.end());
    EXPECT_EQ(unique.size(), 102);
    EXPECT_EQ(*unique.begin(), 0);
    EXPECT_EQ(*unique.rbegin(), 101);
    EXPECT_EQ(std::ranges::count(deck, 2), 2);
    EXPECT_EQ(std::ranges::count(deck, 101), 1);
}

UNIT_TEST(MM8ArcomageRules, OwnedSettingsAndOriginalQuestLockedReward) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto exe = mm8::Executable(data->read("mm8-rel.exe"));
    const auto conditions = mm8::decodeArcomageConditions(exe);
    const auto cards = mm8::decodeArcomageCards(exe);
    EXPECT_EQ(cards[28].slot, 40);
    EXPECT_EQ(cards[56].slot, 80);
    EXPECT_EQ(cards[91].slot, 33);
    EXPECT_EQ(cards[91].to_player_wall, 98);
    EXPECT_EQ(cards[95].compare_param, CHECK_TOWER_GREATER_THAN_ENEMY_WALL);
    EXPECT_EQ(cards[95].to_enemy_tower, -8);
    EXPECT_EQ(cards[95].to_enemy_buildings2, -8);
    EXPECT_EQ(cards.back().slot, 113);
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
    const std::string items(data->textData("items.txt").str());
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
