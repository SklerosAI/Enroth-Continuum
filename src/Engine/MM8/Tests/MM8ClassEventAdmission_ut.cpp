#include <array>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/MM8/MM8ClassEventAdmission.h"

namespace {
EvtInstruction classEventVariable(EvtOpcode opcode, EvtVariable variable, int value = 0) {
    EvtInstruction result(opcode);
    result.gameTitle = GameTitle::MM8;
    result.data.variable_descr = {variable, value};
    return result;
}
} // namespace

UNIT_TEST(MM8ClassEventAdmission, ScanIncludesLaterAndUnreachedWritesWithoutExecutingOrChoosingTargets) {
    const std::array<size_t, 1> occupied = {7};
    std::array<uint8_t, 52> forms = {};
    forms[7] = 1;
    for (EvtOpcode opcode : {EVENT_Set, EVENT_Add}) {
        const std::array function = {classEventVariable(EVENT_Add, VAR_Experience, 111), EvtInstruction(EVENT_Exit),
            classEventVariable(opcode, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION))};
        EXPECT_TRUE(mm8::writesNativeClass(function));
        EXPECT_FALSE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
        forms[7] = 0;
        EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
        forms[7] = 1;
    }
}

UNIT_TEST(MM8ClassEventAdmission, CompareOnlyAndOtherVariableWritesRemainOutsideTheGuard) {
    const std::array<size_t, 1> occupied = {7};
    std::array<uint8_t, 52> forms = {};
    forms[7] = 1;
    const std::array function = {classEventVariable(EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT)),
        classEventVariable(EVENT_Subtract, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT)), // MM8.exe changes nothing for it.
        classEventVariable(EVENT_Add, VAR_Experience, 111), classEventVariable(EVENT_Set, VAR_CurrentHP, 3)};
    EXPECT_FALSE(mm8::writesNativeClass(function));
    EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
}

UNIT_TEST(MM8ClassEventAdmission, UnusedRegisteredBodiesDoNotBlockNativePartyButLegacyZeroCanBeReached) {
    const std::array<size_t, 1> occupied = {7};
    std::array<uint8_t, 52> forms = {};
    forms[0] = forms[49] = forms[51] = 1;
    const std::array function = {classEventVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION))};
    EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
    EXPECT_FALSE(mm8::admitsNativeClassEvent(function, forms, occupied, false));
    forms[0] = 0;
    EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, false));
}

UNIT_TEST(MM8ClassEventAdmission, NativeRecruitOperandsExpandPotentialRecipientsBeforeEarlierRewards) {
    const std::array<size_t, 1> occupied = {7};
    std::array<uint8_t, 52> forms = {};
    forms[49] = 1;
    std::vector function = {classEventVariable(EVENT_Add, VAR_Experience, 111),
        classEventVariable(EVENT_Add, VAR_MM8_Players, 49),
        classEventVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION))};
    EXPECT_FALSE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
    function[1].data.variable_descr.value = 48;
    EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
    function[1].opcode = EVENT_Subtract; // Dismissal does not introduce a new participant.
    function[1].data.variable_descr.value = 49;
    EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
}

UNIT_TEST(MM8ClassEventAdmission, MalformedRecruitCannotNarrowRegisteredPotentialButNativeBehaviorIsUntouched) {
    const std::array<size_t, 1> occupied = {7};
    std::array<uint8_t, 52> forms = {};
    forms[51] = 1;
    for (int index : {-1, 50, 999}) {
        const std::array function = {classEventVariable(EVENT_Add, VAR_MM8_Players, index),
            classEventVariable(EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION))};
        EXPECT_FALSE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
        forms[51] = 0;
        EXPECT_TRUE(mm8::admitsNativeClassEvent(function, forms, occupied, true));
        forms[51] = 1;
    }
}
