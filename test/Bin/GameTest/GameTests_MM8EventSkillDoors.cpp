#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8EventSkillDoorTestHelpers.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Resources/EngineFileSystem.h"

namespace {
void seedSkills() {
    for (int native = 29; native <= 34; ++native)
        pParty->pCharacters[0].setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    pParty->pCharacters.rosterAt(49).setSkillValue(SKILL_REGENERATION, CombinedSkillValue::novice(11)); // Inactive retained witness.
}
void witness() {
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).getSkillValue(SKILL_REGENERATION), CombinedSkillValue::novice(11));
}
using Files = std::array<std::optional<std::string>, 4>;
constexpr std::array<const char *, 4> slots = {"saves/save000.mm8", "saves/save000.mm8.bak", "saves/quicksave0.mm8", "saves/quicksave0.mm8.bak"};
Files files() {
    Files result;
    for (size_t i = 0; i < slots.size(); ++i)
        if (ufs->exists(slots[i]))
            result[i] = ufs->read(slots[i]).str();
    return result;
}
void unchanged(const Files &before, bool primaryOnly = false) {
    for (size_t i = 0; i < (primaryOnly ? 2u : slots.size()); ++i) {
        EXPECT_EQ(ufs->exists(slots[i]), before[i].has_value());
        if (before[i])
            EXPECT_EQ(ufs->read(slots[i]).str(), *before[i]);
    }
}
} // namespace

GAME_TEST(MM8EventSkills, NativeSixSelectorModScriptsUseStoredOwnersOrExplicitUnhandledMode) {
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    const auto host = event_fix_test::findHost(game);
    ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8EventSkills.setValue(fixed);
        seedSkills();
        ASSERT_NO_FATAL_FAILURE(event_fix_test::skillInputs(game, host));
        ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, fixed ? 5 : 0));
        ASSERT_NO_FATAL_FAILURE(witness());
    }
    EXPECT_FALSE(isEvtVariableValueValid(EVENT_Set, VAR_MM8_RegenerationSkill, 64));
    EXPECT_FALSE(isEvtVariableValueValid(EVENT_Add, VAR_MM8_RegenerationSkill, 512));
    EXPECT_FALSE(isEvtVariableValueValid(EVENT_Subtract, VAR_MM8_RegenerationSkill, 64));
}

GAME_TEST(MM8EventClass, ModScriptClassSubtractChangesNothingAndTheScriptGoesOn) {
    // An MM8 script that subtracted a class stopped the game with an exception, and one that subtracted a number past
    // MM8's classes could not be loaded. MM8.exe skips the step whatever the number, while Add still changes the class.
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    const auto host = event_fix_test::findHost(game);
    ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
    constexpr int nativeCleric = 2;
    constexpr int pastLastClass = 16;
    for (const auto &[opcode, operand] : {std::pair{EVENT_Subtract, nativeCleric}, std::pair{EVENT_Subtract, pastLastClass},
                                          std::pair{EVENT_Add, nativeCleric}}) {
        SCOPED_TRACE(fmt::format("opcode {} operand {}", std::to_underlying(opcode), operand));
        using event_fix_test::record;
        using event_fix_test::variable;
        const std::string script = record(host.event, 0, EVENT_ForPartyMember, std::string(1, '\0')) +
            record(host.event, 1, opcode, variable(std::to_underlying(VAR_Class), operand)) +
            record(host.event, 2, EVENT_Set, variable(125, 1)) + record(host.event, 3, EVENT_Exit);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::bindEventScript(game, script));
        pParty->pCharacters[0].classType = CLASS_MM8_KNIGHT;
        engine->_persistentVariables.mapVars[0] = 0;
        auto classes = charTapes.custom(0, [](const Character &member) { return member.classType; });
        auto continued = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[0]); });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(event_fix_test::click(game, host));
        test.stopTaping();
        EXPECT_EQ(classes, opcode == EVENT_Add ? tape(CLASS_MM8_KNIGHT, CLASS_MM8_CLERIC) : tape(CLASS_MM8_KNIGHT));
        EXPECT_EQ(continued, tape(0, 1));
    }
}

GAME_TEST(MM8DoorSwitch, DecodedActionThreeRetainsEveryNativeStateAndContinuousDirectionTime) {
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    const int index = event_fix_test::doorIndex();
    game.goToInventory(0); // Pause world updates while observing the exact decoded EVT transaction.
    game.runGameRoutine([&] {
        auto &door = pIndoor->doors[index];
        ScopedRollback<BLVDoor> restoreDoor(&door, door);
        const int openMs = 1000 * door.moveLength / door.openSpeed;
        const int closeMs = 1000 * door.moveLength / door.closeSpeed;
        const auto program = EvtProgram::load(Blob::fromString(event_fix_test::doorScript({0, 1}, door.doorId, DOOR_ACTION_SWITCH)), GameTitle::MM8);
        const auto &instruction = program.instruction(1, 0);
        ASSERT_EQ(instruction.data.door_descr.door_action, DOOR_ACTION_SWITCH);
        for (bool fixed : {true, false}) {
            engine->config->gameplay.FixDoorStateSwitch.setValue(fixed);
            for (DoorState state : {DOOR_OPEN, DOOR_CLOSED, DOOR_OPENING, DOOR_CLOSING}) {
                SCOPED_TRACE(fixed);
                SCOPED_TRACE(std::to_underlying(state));
                door.state = state;
                const int before = state == DOOR_OPENING ? openMs / 4 : state == DOOR_CLOSING ? closeMs / 4 : 0;
                door.timeSinceTriggered = Duration::fromRealtimeMilliseconds(before);
                ASSERT_EQ(EvtInterpreter().executeInstruction(instruction).type, EVT_FLOW_NEXT);
                const bool opens = state == DOOR_CLOSED || state == DOOR_CLOSING;
                EXPECT_EQ(door.state, fixed ? opens ? DOOR_OPENING : DOOR_CLOSING : state);
                const int expected = state == DOOR_OPENING ? closeMs - before * door.openSpeed / door.closeSpeed :
                    state == DOOR_CLOSING ? openMs - before * door.closeSpeed / door.openSpeed : 0;
                EXPECT_EQ(door.timeSinceTriggered, Duration::fromRealtimeMilliseconds(fixed ? expected : before));
            }
        }
    });
}

GAME_TEST(MM8DoorSwitch, ModdedNativeFaceInputReversesAMovingDoorWithoutJumpingItsMesh) {
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    const auto host = event_fix_test::findHost(game);
    const int index = event_fix_test::doorIndex(host.face);
    ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        auto &door = pIndoor->doors[index];
        engine->config->gameplay.FixDoorStateSwitch.setValue(fixed);
        game.runGameRoutine([&] { switchDoorAnimation(door.doorId, DOOR_ACTION_CLOSE); }); // Declared quiescent setup.
        for (int frame = 0; frame < 1200 && door.state != DOOR_CLOSED; ++frame)
            game.tick();
        ASSERT_EQ(door.state, DOOR_CLOSED);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::bindEventScript(game, event_fix_test::doorScript(host, door.doorId, DOOR_ACTION_OPEN)));
        ASSERT_NO_FATAL_FAILURE(event_fix_test::click(game, host));
        const int openMs = 1000 * door.moveLength / door.openSpeed;
        for (int frame = 0; frame < 1200 && door.timeSinceTriggered.realtimeMilliseconds() < openMs * 2 / 5; ++frame)
            game.tick();
        ASSERT_EQ(door.state, DOOR_OPENING);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::bindEventScript(game, event_fix_test::doorScript(host, door.doorId, DOOR_ACTION_SWITCH)));
        game.pointMouseAtFace(host.face);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::face(host.face));
        const Vec3f vertex = pIndoor->vertices[door.pVertexIDs[0]];
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(door.state, fixed ? DOOR_CLOSING : DOOR_OPENING);
        EXPECT_LE((pIndoor->vertices[door.pVertexIDs[0]] - vertex).length(), std::max(door.openSpeed, door.closeSpeed) / 4.0f + 2);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
    }
}

GAME_TEST(MM8EventSkillsProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(event_fix_test::create(game));
    const auto host = event_fix_test::findHost(game);
    engine->config->gameplay.FixMM8EventSkills.setValue(true);
    seedSkills();
    {
        ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::skillInputs(game, host));
    }
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 5));
    ASSERT_NO_FATAL_FAILURE(witness());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(primary->party(), 5));
    EXPECT_EQ(primary->party().pCharacters.rosterAt(49).getSkillValue(SKILL_REGENERATION), CombinedSkillValue::novice(11));
}

GAME_TEST(MM8EventSkillsProfile, DISABLED_ContinueProfile) {
    const auto before = files();
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 5));
    const auto host = event_fix_test::findHost(game);
    engine->config->gameplay.FixMM8EventSkills.setValue(true);
    {
        ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::skillInputs(game, host, true));
    }
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 6));
    ASSERT_NO_FATAL_FAILURE(witness());
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto continued = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(continued->party(), 6));
    ASSERT_NO_FATAL_FAILURE(unchanged(before, true));
}

GAME_TEST(MM8EventSkillsProfile, DISABLED_VerifyRetainedProfile) {
    const auto before = files();
    engine->config->gameplay.FixMM8EventSkills.setValue(false); // Execution policy does not disable valid saved skill owners.
    const auto primary = fortune_test::saved("save000.mm8");
    const auto continued = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 5));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *continued));
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 6));
    ASSERT_NO_FATAL_FAILURE(witness());
    const auto host = event_fix_test::findHost(game);
    {
        ScopedRollback<EvtProgram> restoreProgram(&engine->_localEventMap, engine->_localEventMap);
        ASSERT_NO_FATAL_FAILURE(event_fix_test::skillInputs(game, host));
    }
    ASSERT_NO_FATAL_FAILURE(event_fix_test::expectSkills(*pParty, 6));
    ASSERT_NO_FATAL_FAILURE(unchanged(before));
}
