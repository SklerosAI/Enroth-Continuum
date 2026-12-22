#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/MM8/MM8DataFixes.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8QuestDataFixes.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"

#include "Library/Binary/BinarySerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Streams/MemoryInputStream.h"

struct Census {
    std::map<EvtOpcode, int> opcodes;
    std::map<std::pair<EvtOpcode, EvtTargetCharacter>, int> selectors;
    std::set<EvtVariable> variables;
    int misorderedSteps = 0;
    int danglingJumps = 0;
};

static void forEachRecord(std::string_view script, const std::function<void(int, const EvtInstruction &)> &callback) {
    const auto *pos = reinterpret_cast<const uint8_t *>(script.data());
    const uint8_t *const end = pos + script.size();
    while (pos < end) {
        size_t size = *pos + 1;
        MemoryInputStream stream(pos + 1, size - 1);
        const int event = fromStream<uint16_t>(stream);
        callback(event, EvtInstruction::parse(stream, size, GameTitle::MM8));
        pos += size;
    }
}

static std::vector<int> jumpTargets(const EvtInstruction &ir) {
    switch (ir.opcode) {
    case EVENT_Compare:
    case EVENT_InputString:
    case EVENT_CheckSkill:
    case EVENT_OnCanShowDialogItemCmp:
    case EVENT_IsActorKilled:
    case EVENT_CanShowTopic_IsActorKilled:
    case EVENT_CheckSeason:
    case EVENT_CheckItemsCount:
    case EVENT_IsTotalBountyHuntingAwardInRange:
    case EVENT_IsNPCInParty:
    case EVENT_Jmp:
        return {ir.target_step};
    case EVENT_RandomGoTo: {
        std::vector<int> result;
        for (int i = 0; i < ir.data.random_goto_descr.random_goto_len; ++i)
            result.push_back(ir.data.random_goto_descr.random_goto[i]);
        return result;
    }
    default:
        return {};
    }
}

static void count(std::string_view script, Census *census) {
    std::map<int, int> nextStep;
    std::map<int, std::set<int>> steps;
    std::map<int, std::vector<int>> targets;
    forEachRecord(script, [&](int event, const EvtInstruction &ir) {
        census->opcodes[ir.opcode]++;
        if (ir.opcode == EVENT_ForPartyMember || ir.opcode == EVENT_CharacterAnimation || ir.opcode == EVENT_ShowFace ||
            ir.opcode == EVENT_ReceiveDamage)
            census->selectors[{ir.opcode, ir.who}]++;
        if (ir.opcode == EVENT_Compare || ir.opcode == EVENT_Add || ir.opcode == EVENT_Subtract || ir.opcode == EVENT_Set ||
            ir.opcode == EVENT_OnCanShowDialogItemCmp)
            census->variables.insert(ir.data.variable_descr.type);
        if (ir.step == -1)
            return; // A hint takes no step.
        census->misorderedSteps += ir.step != nextStep[event];
        nextStep[event] = ir.step + 1;
        steps[event].insert(ir.step);
        for (int target : jumpTargets(ir))
            targets[event].push_back(target);
    });
    for (const auto &[event, list] : targets)
        for (int target : list)
            census->danglingJumps += !steps[event].contains(target);
}

static std::set<EvtVariable> mapVariables(std::initializer_list<int> indices) {
    std::set<EvtVariable> result;
    for (int index : indices)
        result.insert(static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + index));
    return result;
}

static std::set<EvtVariable> historyVariables(std::initializer_list<int> indices) {
    std::set<EvtVariable> result;
    for (int index : indices)
        result.insert(static_cast<EvtVariable>(std::to_underlying(VAR_History_0) + index));
    return result;
}

static std::string record(uint16_t id, EvtOpcode opcode, const std::string &payload) {
    std::string result;
    result.push_back(static_cast<char>(4 + payload.size())); // Size excludes the length byte.
    result.push_back(static_cast<char>(id));
    result.push_back(static_cast<char>(id >> 8));
    result.push_back(0); // Step.
    result.push_back(static_cast<char>(opcode));
    return result + payload;
}

UNIT_TEST(MM8EvtCensus, ShippedScriptsUseOnlyTheLedgeredOperations) {
    // Every opcode, selector and variable the 62 MM8 scripts use, with steps in order and every jump landing on a step.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    Census shipped;
    Census patched;
    const std::vector<std::string> names = data->textNames(".evt");
    for (const std::string &name : names) {
        SCOPED_TRACE(name);
        const std::string original(data->textData(name).str());
        count(original, &shipped);
        std::optional<std::string> fixed = mm8::patchedQuestDataFile(GameTitle::MM8, name, original, true, true, true, true,
                                                                     true, true, true, true, true, true, true, true, true,
                                                                     true, true, true);
        if (!fixed)
            fixed = mm8::patchedDataFile(GameTitle::MM8, name, original, true, true);
        count(fixed ? *fixed : original, &patched);
    }
    EXPECT_EQ(names.size(), 62u);

    const std::map<EvtOpcode, int> opcodes = {
        {EVENT_Exit, 6583}, {EVENT_SpeakInHouse, 718}, {EVENT_PlaySound, 63}, {EVENT_MouseOver, 5350},
        {EVENT_MoveToMap, 144}, {EVENT_OpenChest, 1200}, {EVENT_SetTexture, 73}, {EVENT_ShowMovie, 8},
        {EVENT_SetSprite, 10}, {EVENT_Compare, 1234}, {EVENT_ChangeDoorState, 3317}, {EVENT_Add, 1090},
        {EVENT_Subtract, 326}, {EVENT_Set, 394}, {EVENT_SummonMonsters, 51}, {EVENT_CastSpell, 166},
        {EVENT_SpeakNPC, 20}, {EVENT_SetFacesBit, 187}, {EVENT_RandomGoTo, 73}, {EVENT_InputString, 3},
        {EVENT_StatusText, 232}, {EVENT_ShowMessage, 764}, {EVENT_OnTimer, 36}, {EVENT_ToggleIndoorLight, 59},
        {EVENT_SummonItem, 59}, {EVENT_ForPartyMember, 376}, {EVENT_Jmp, 1146}, {EVENT_OnMapReload, 287},
        {EVENT_SetNPCTopic, 212}, {EVENT_MoveNPC, 36}, {EVENT_GiveItem, 58}, {EVENT_ChangeEvent, 22},
        {EVENT_OnCanShowDialogItemCmp, 98}, {EVENT_EndCanShowDialogItem, 166}, {EVENT_SetCanShowDialogItem, 168},
        {EVENT_SetNPCGroupNews, 27}, {EVENT_SetNPCGreeting, 23}, {EVENT_IsActorKilled, 44}, {EVENT_OnMapLeave, 300},
        {EVENT_ToggleActorGroupFlag, 119}, {EVENT_CharacterAnimation, 95}, {EVENT_StopAnimation, 4},
        {EVENT_CheckItemsCount, 20}, {EVENT_RemoveItems, 20}, {EVENT_SpecialJump, 7},
        {EVENT_IsTotalBountyHuntingAwardInRange, 3}, {EVENT_IsNPCInParty, 4},
    };
    EXPECT_EQ(shipped.opcodes, opcodes);

    const std::map<std::pair<EvtOpcode, EvtTargetCharacter>, int> selectors = {
        {{EVENT_ForPartyMember, CHOOSE_PLAYER1}, 58}, {{EVENT_ForPartyMember, CHOOSE_PLAYER2}, 25},
        {{EVENT_ForPartyMember, CHOOSE_PLAYER3}, 25}, {{EVENT_ForPartyMember, CHOOSE_PLAYER4}, 25},
        {{EVENT_ForPartyMember, CHOOSE_PLAYER5}, 25}, {{EVENT_ForPartyMember, CHOOSE_PARTY}, 205},
        {{EVENT_ForPartyMember, CHOOSE_ACTIVE}, 13}, {{EVENT_CharacterAnimation, CHOOSE_ACTIVE}, 95},
    };
    EXPECT_EQ(shipped.selectors, selectors);

    std::set<EvtVariable> variables = {
        VAR_ActualAccuracy, VAR_ActualEndurance, VAR_ActualIntellect, VAR_ActualLuck, VAR_ActualMight,
        VAR_ActualPersonality, VAR_ActualSpeed, VAR_AirResistance, VAR_AutoNotes, VAR_Award, VAR_BaseAccuracy,
        VAR_BaseEndurance, VAR_BaseIntellect, VAR_BaseLuck, VAR_BaseMight, VAR_BasePersonality, VAR_BaseSpeed, VAR_Class,
        VAR_Counter1, VAR_Counter10, VAR_Counter6, VAR_Counter7, VAR_Counter8, VAR_Counter9, VAR_CurrentHP,
        VAR_CurrentSP, VAR_DayOfWeek, VAR_Dead, VAR_DiseasedGreen, VAR_DiseasedYellow, VAR_Drunk, VAR_EarthResistance,
        VAR_Experience, VAR_FireResistance, VAR_FireResistanceBonus, VAR_FixedFood, VAR_FixedGold, VAR_GoldInBank,
        VAR_IntellectBonus, VAR_Invisible, VAR_MM8_Players, VAR_MaxHP, VAR_MaxSP, VAR_MightBonus, VAR_NumSkillPoints,
        VAR_PersonalityBonus, VAR_PlayerBits, VAR_PlayerItemInHands, VAR_PoisonedGreen, VAR_PoisonedYellow,
        VAR_QBits_QuestsDone, VAR_RepairSkill, VAR_WaterResistance,
    };
    variables.merge(mapVariables({0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 19, 20, 21, 22, 23, 24, 25, 26, 27, 29, 30, 31,
                                  32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53}));
    variables.merge(historyVariables({2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17}));
    EXPECT_EQ(shipped.variables, variables);

    EXPECT_EQ(shipped.misorderedSteps, 0);
    EXPECT_EQ(shipped.danglingJumps, 0);

    // The default-on script fixes reuse the shipped operations, but for one variable, and keep steps and jumps whole.
    for (const auto &[opcode, records] : patched.opcodes)
        EXPECT_TRUE(opcodes.contains(opcode)) << std::to_underlying(opcode);
    for (const auto &[selector, records] : patched.selectors)
        EXPECT_TRUE(selectors.contains(selector)) << std::to_underlying(selector.first);
    std::set<EvtVariable> patchedVariables = variables;
    patchedVariables.insert(VAR_PerceptionSkill); // The trash heap fix checks Perception where the heaps check Repair.
    for (EvtVariable variable : patched.variables)
        EXPECT_TRUE(patchedVariables.contains(variable)) << std::to_underlying(variable);
    EXPECT_TRUE(patched.variables.contains(VAR_PerceptionSkill));
    EXPECT_EQ(patched.misorderedSteps, 0);
    EXPECT_EQ(patched.danglingJumps, 0);
}

UNIT_TEST(MM8EvtCensus, NativeDispatcherStepsOverHeadersAndTopicChecks) {
    // MM8-Rel.exe dispatches opcodes 1 to 68 through a jump table, and sends the ones without an effect to the code
    // that moves on to the next step.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const mm8::Executable exe(data->read("mm8-rel.exe"));
    constexpr uint32_t table = 0x446744;
    constexpr uint32_t nextStep = 0x4465AD;
    EXPECT_EQ(exe.u8(0x4447D5), 67); // The bounds check before the table, opcode minus one.
    const auto target = [&](EvtOpcode opcode) { return exe.u32(table + 4 * (std::to_underlying(opcode) - 1)); };

    std::set<int> steppedOver;
    for (int opcode = 1; opcode <= 68; ++opcode)
        if (target(static_cast<EvtOpcode>(opcode)) == nextStep)
            steppedOver.insert(opcode);
    const std::set<int> expected = {
        std::to_underlying(EVENT_MM6_Opcode20), std::to_underlying(EVENT_MM6_Opcode27),
        std::to_underlying(EVENT_MM6_Opcode28), std::to_underlying(EVENT_OnTimer), std::to_underlying(EVENT_OnMapReload),
        std::to_underlying(EVENT_OnLongTimer), std::to_underlying(EVENT_OnCanShowDialogItemCmp),
        std::to_underlying(EVENT_EndCanShowDialogItem), std::to_underlying(EVENT_SetCanShowDialogItem),
        std::to_underlying(EVENT_CanShowTopic_IsActorKilled), std::to_underlying(EVENT_OnMapLeave),
        std::to_underlying(EVENT_OnDateTimer),
    };
    EXPECT_EQ(steppedOver, expected);

    EXPECT_EQ(target(EVENT_MouseOver), target(EVENT_LocationName)); // A hint gives its step back, it takes none.
    EXPECT_NE(target(EVENT_MouseOver), nextStep);
    for (EvtOpcode opcode : {EVENT_SetActorGroup, EVENT_ChangeGroup, EVENT_ChangeGroupAlly})
        EXPECT_NE(target(opcode), nextStep) << std::to_underlying(opcode); // Native handlers no shipped script reaches.
}

UNIT_TEST(MM8EvtCensus, GroupOpcodesAreRefusedAtLoad) {
    // A script with an actor group opcode failed an assert while loading. No shipped MM8 script uses one.
    for (EvtOpcode opcode : {EVENT_SetActorGroup, EVENT_ChangeGroup, EVENT_ChangeGroupAlly}) {
        SCOPED_TRACE(std::to_underlying(opcode));
        const std::string source = record(1, opcode, std::string(8, '\1'));
        EXPECT_THROW((void) EvtProgram::load(Blob::fromString(source), GameTitle::MM8), Exception);
    }
}

UNIT_TEST(MM8EvtCensus, ClickableFacesThatStartAtATriggerHeader) {
    // Clicking these faces runs their event from a trigger header. Only d25 event 6 has steps past it besides Exit.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::map<std::string, EvtProgram> programs;
    for (const std::string &name : data->textNames(".evt"))
        programs.emplace(name.substr(0, name.size() - 4), EvtProgram::load(data->textData(name), GameTitle::MM8));
    std::map<std::pair<std::string, int>, int64_t> found;
    const auto check = [&](const std::string &map, int event) {
        const auto program = programs.find(map);
        if (!event || program == programs.end() || !program->second.hasEvent(event))
            return;
        const std::vector<EvtInstruction> &function = program->second.function(event);
        const auto first = std::ranges::find(function, 0, &EvtInstruction::step);
        if (first == function.end())
            return;
        switch (first->opcode) {
        case EVENT_OnTimer:
        case EVENT_OnMapReload:
        case EVENT_OnLongTimer:
        case EVENT_OnMapLeave:
        case EVENT_OnDateTimer:
            found[{map, event}] = std::ranges::count_if(function, [](const EvtInstruction &ir) { return ir.step >= 0; });
            break;
        default:
            break;
        }
    };
    const uint32_t clickable = std::to_underlying(FACE_CLICKABLE);
    for (const std::string &name : data->mapNames(".blv")) {
        auto map = std::make_unique<IndoorLocation_MM8>();
        decodeMM8IndoorBase(data->gamesData(name), map.get());
        const std::string stem = name.substr(0, name.size() - 4);
        for (const auto &face : map->faces) {
            ASSERT_LT(face.faceExtraId, map->faceExtras.size());
            if (face.attributes & clickable)
                check(stem, map->faceExtras[face.faceExtraId].uEventID);
        }
        for (const auto &decoration : map->decorations)
            check(stem, decoration.uEventID);
    }
    for (const std::string &name : data->mapNames(".odm")) {
        auto map = std::make_unique<OutdoorLocation_MM8>();
        decodeMM8OutdoorBase(data->gamesData(name), map.get());
        const std::string stem = name.substr(0, name.size() - 4);
        for (const auto &model : map->modelExtras)
            for (const auto &face : model.faces)
                if (face.attributes & clickable)
                    check(stem, face.eventId);
        for (const auto &decoration : map->decorations)
            check(stem, decoration.uEventID);
    }

    const std::map<std::pair<std::string, int>, int64_t> expected = {
        {{"d19", 10}, 2}, {{"d25", 4}, 2}, {{"d25", 5}, 2}, {{"d25", 6}, 7}, {{"d31", 5}, 2}, {{"d44", 6}, 2},
        {{"d44", 7}, 2},
    };
    EXPECT_EQ(found, expected);
}
