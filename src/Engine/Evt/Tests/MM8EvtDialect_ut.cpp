#include <array>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM8EvtDialect.h"
#include "Engine/Objects/CharacterEnums.h"

#include "Library/Binary/BinarySerialization.h"
#include "Library/Serialization/Serialization.h"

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

static std::string record(uint16_t id, EvtOpcode opcode, const std::string &payload) {
    std::string result;
    result.push_back(static_cast<char>(4 + payload.size())); // Size excludes the length byte.
    result.push_back(static_cast<char>(id));
    result.push_back(static_cast<char>(id >> 8));
    result.push_back(0); // Step.
    result.push_back(static_cast<char>(opcode));
    return result + payload;
}

static std::string bytes(std::initializer_list<int> values) {
    std::string result;
    for (int value : values)
        result.push_back(static_cast<char>(value));
    return result;
}

static EvtProgram loadMM8(const std::string &source) {
    return EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
}

UNIT_TEST(MM8EvtDialect, VariablesTranslateToEngineMeanings) {
    // MM8 numbers its skills differently and has two more, so later variables sit two above MM7's.
    EXPECT_EQ(mm8EvtVariable(0x43), static_cast<EvtVariable>(0x43));
    EXPECT_EQ(mm8EvtVariable(0x44), VAR_StaffSkill);
    EXPECT_EQ(mm8EvtVariable(0x44 + 26), static_cast<EvtVariable>(std::to_underlying(VAR_FIRST_SKILL) + std::to_underlying(SKILL_REPAIR)));
    EXPECT_EQ(mm8EvtVariable(0x44 + 38), VAR_LearningSkill);
    EXPECT_EQ(mm8EvtVariable(0x44 + 21), VAR_MM8_DarkElfAbilitySkill);
    EXPECT_EQ(mm8EvtVariable(0x44 + 30), VAR_MM8_RegenerationSkill);
    EXPECT_EQ(mm8EvtVariable(0x6B), VAR_Cursed);
    EXPECT_EQ(mm8EvtVariable(0x7D), VAR_MapPersistentVariable_0);
    EXPECT_EQ(mm8EvtVariable(0x7D + 74), static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + 74));
    EXPECT_EQ(mm8EvtVariable(0x7D + 75), VAR_MapPersistentDecorVariable_0); // MM8 keeps MM7's decoration split.
    EXPECT_EQ(mm8EvtVariable(0x134), VAR_GoldInBank);
    EXPECT_EQ(mm8EvtVariable(0x13D), VAR_ItemEquipped);
    EXPECT_EQ(mm8EvtVariable(0x13E), VAR_MM8_Players);
    EXPECT_THROW((void) mm8EvtVariable(0x13F), Exception);
}

UNIT_TEST(MM8EvtDialect, SelectorsAddAFifthMember) {
    // MM8 selects party members 0 to 4, then the party, a random member and the current member.
    EXPECT_EQ(mm8EvtTarget(3), CHOOSE_PLAYER4);
    EXPECT_EQ(mm8EvtTarget(4), CHOOSE_PLAYER5);
    EXPECT_EQ(mm8EvtTarget(5), CHOOSE_PARTY);
    EXPECT_EQ(mm8EvtTarget(6), CHOOSE_RANDOM);
    EXPECT_EQ(mm8EvtTarget(7), CHOOSE_ACTIVE);
    EXPECT_THROW((void) mm8EvtTarget(8), Exception);
}

UNIT_TEST(MM8EvtDialect, ClassOperandsTranslateOnlyForMm8) {
    const auto source = record(1, EVENT_Set, bytes({2, 0, 4, 0, 0, 0}));
    const auto mm8 = loadMM8(source);
    EXPECT_EQ(mm8.instruction(1, 0).data.variable_descr.type, VAR_Class);
    EXPECT_EQ(mm8.instruction(1, 0).data.variable_descr.value, std::to_underlying(CLASS_MM8_KNIGHT));
    const auto mm7 = EvtProgram::load(Blob::fromString(source), GameTitle::MM7);
    EXPECT_EQ(mm7.instruction(1, 0).data.variable_descr.value, 4);
    EXPECT_THROW(loadMM8(record(1, EVENT_Set, bytes({2, 0, 16, 0, 0, 0}))), Exception);
}

UNIT_TEST(MM8EvtDialect, ClassSubtractLoadsWithAnyOperand) {
    // An MM8 script that subtracted a class number outside MM8's sixteen classes failed to load, though MM8.exe skips
    // a class Subtract whatever its operand.
    const auto subtract = loadMM8(record(1, EVENT_Subtract, bytes({2, 0, 16, 0, 0, 0})));
    EXPECT_EQ(subtract.instruction(1, 0).opcode, EVENT_Subtract);
    EXPECT_EQ(subtract.instruction(1, 0).data.variable_descr.type, VAR_Class);
    EXPECT_EQ(subtract.instruction(1, 0).data.variable_descr.value, 16);
    for (EvtOpcode opcode : {EVENT_Add, EVENT_Set})
        EXPECT_THROW(loadMM8(record(1, opcode, bytes({2, 0, 16, 0, 0, 0}))), Exception);
}

UNIT_TEST(MM8EvtDialect, OwnedScriptsParse) {
    // Every MM8 event script loads, with 16-bit MoveToMap houses and the fifth party member.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const std::vector<std::string> names = data->textNames(".evt");
    ASSERT_FALSE(names.empty());
    bool wideHouse = false;
    bool fifthMember = false;
    for (const std::string &name : names) {
        SCOPED_TRACE(name);
        const Blob script = data->textData(name);
        EXPECT_NO_THROW((void) EvtProgram::load(script, GameTitle::MM8));
        forEachInstruction(script, [&](const EvtInstruction &ir) {
            wideHouse |= ir.opcode == EVENT_MoveToMap && std::to_underlying(ir.data.move_map_descr.house_id) > 255;
            fifthMember |= ir.who == CHOOSE_PLAYER5;
        });
    }
    EXPECT_TRUE(wideHouse);
    EXPECT_TRUE(fifthMember);
}

UNIT_TEST(MM8EvtDialect, RecordsUseMM8Layouts) {
    // MM8 records carry a 16-bit house, an invisible-as-dead flag, a roster id and five-member selectors.
    std::string moveToMap = std::string(24, '\0') + bytes({0x2C, 0x01, 3}) + std::string("out01.odm\0", 10);
    std::string isActorKilled = bytes({0, 7, 0, 0, 0, 2, 1, 4});
    std::string isNpcInParty = bytes({12, 0, 0, 0, 9});
    std::string compare = bytes({0x7D, 0, 1, 0, 0, 0, 6});
    EvtProgram program = loadMM8(record(1, EVENT_MoveToMap, moveToMap) + record(2, EVENT_IsActorKilled, isActorKilled) +
                                 record(3, EVENT_IsNPCInParty, isNpcInParty) + record(4, EVENT_ForPartyMember, bytes({4})) +
                                 record(5, EVENT_Compare, compare));

    EXPECT_EQ(std::to_underlying(program.instruction(1, 0).data.move_map_descr.house_id), 300);
    EXPECT_EQ(program.instruction(1, 0).data.move_map_descr.exit_pic_id, 3);
    EXPECT_EQ(program.instruction(1, 0).str, "out01.odm");
    EXPECT_EQ(program.instruction(2, 0).data.actor_descr.invisible_as_dead, 1);
    EXPECT_EQ(program.instruction(2, 0).target_step, 4);
    EXPECT_EQ(program.instruction(3, 0).data.roster_id, 12);
    EXPECT_EQ(program.instruction(3, 0).target_step, 9);
    EXPECT_EQ(program.instruction(4, 0).who, CHOOSE_PLAYER5);
    EXPECT_EQ(program.instruction(5, 0).data.variable_descr.type, VAR_MapPersistentVariable_0);
}

UNIT_TEST(MM8EvtDialect, MalformedRecordsAreRefused) {
    // Truncated MM8 records, unknown selectors and variables, and MM8-only opcodes elsewhere fail to load.
    std::string shortMoveToMap = std::string(24, '\0') + bytes({1, 3, 0});
    EXPECT_THROW(loadMM8(record(1, EVENT_MoveToMap, shortMoveToMap)), Exception);
    EXPECT_THROW(loadMM8(record(1, EVENT_IsNPCInParty, bytes({12, 0, 0, 0}))), Exception);
    EXPECT_THROW(loadMM8(record(1, EVENT_CheckItemsCount, bytes({1, 0, 2, 0, 3, 0}))), Exception);
    EXPECT_THROW(loadMM8(record(1, EVENT_ForPartyMember, bytes({8}))), Exception);
    EXPECT_THROW(EvtProgram::load(Blob::fromString(record(1, EVENT_IsNPCInParty, bytes({12, 0, 0, 0, 9}))), GameTitle::MM7), Exception);
}

UNIT_TEST(MM8EvtDialect, DateOperandsRetainNativeWidthsAndShiftedEnableReads) {
    const auto program = loadMM8(record(90, EVENT_OnDateTimer, bytes({62, 24, 28, 4, 12, 0x94, 4, 2})) +
        record(91, EVENT_EnableDateTimer, bytes({0x3D, 0, 1})) + record(92, EVENT_EnableDateTimer, bytes({0x3D, 2, 0})));
    const auto &registration = program.instruction(90, 0).data.mm8_date_registration;
    EXPECT_EQ(registration.id, 62);
    EXPECT_EQ(registration.dateOperands, (std::array<uint8_t, 4>{24, 28, 4, 12}));
    EXPECT_EQ(registration.fullYearPlusOne, 1172);
    EXPECT_TRUE(registration.enableAfter);
    const auto &disabled = program.instruction(91, 0).data.mm8_date_enable;
    EXPECT_EQ(disabled.nativeId, 0x3D3E);
    EXPECT_FALSE(disabled.on); // Executable consumes the second operand, not the documented third.
    const auto &enabled = program.instruction(92, 0).data.mm8_date_enable;
    EXPECT_EQ(enabled.nativeId, 0x3D3E);
    EXPECT_TRUE(enabled.on);
    EXPECT_THROW(loadMM8(record(90, EVENT_OnDateTimer, bytes({62, 24, 28, 4, 12, 0x94, 4}))), Exception);
    EXPECT_THROW(loadMM8(record(91, EVENT_EnableDateTimer, bytes({0x3D, 1}))), Exception);
}

UNIT_TEST(MM8EvtDialect, SourceOrderedTriggersDoNotChangeLegacySortedEnumeration) {
    auto program = loadMM8(record(90, EVENT_OnDateTimer, bytes({62, 1, 0, 0, 0, 0, 0, 1})) +
        record(10, EVENT_OnMapReload, bytes({0})) + record(5, EVENT_OnDateTimer, bytes({63, 1, 0, 0, 0, 0, 0, 1})));
    auto ordered = program.enumerateTriggersInSourceOrder({EVENT_OnDateTimer, EVENT_OnMapReload});
    ASSERT_EQ(ordered.size(), 3u);
    EXPECT_EQ(ordered[0].eventId, 90);
    EXPECT_EQ(ordered[1].eventId, 10);
    EXPECT_EQ(ordered[2].eventId, 5);
    const auto legacy = program.enumerateTriggers(EVENT_OnDateTimer);
    ASSERT_EQ(legacy.size(), 2u);
    EXPECT_EQ(legacy[0].eventId, 5);
    EXPECT_EQ(legacy[1].eventId, 90);
    const auto copy = program;
    program.clear();
    EXPECT_TRUE(program.enumerateTriggersInSourceOrder({EVENT_OnDateTimer, EVENT_OnMapReload}).empty());
    EXPECT_EQ(copy.enumerateTriggersInSourceOrder({EVENT_OnDateTimer, EVENT_OnMapReload}).size(), 3u);
}

UNIT_TEST(MM8EvtDialect, SpecialJumpUsesNativeUnsignedAnglesAndShiftedHighByteSum) {
    auto program = loadMM8(record(1, EVENT_SpecialJump, bytes({255, 255, 0, 128, 7, 1, 2, 3})));
    const auto &jump = program.instruction(1, 0).data.special_jump_descr;
    EXPECT_EQ(jump.yaw, 65535);
    EXPECT_EQ(jump.pitch, 32768);
    EXPECT_EQ(jump.speed, 7 + ((1 + 2 + 3) << 8)); // Native444843..75, not conventional signed32.
    EXPECT_THROW(EvtProgram::load(Blob::fromString(record(1, EVENT_SpecialJump, bytes({0, 0, 0, 0, 0, 0, 0, 0}))), GameTitle::MM7), Exception);
}
