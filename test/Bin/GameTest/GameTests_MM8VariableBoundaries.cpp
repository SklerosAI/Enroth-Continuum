#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8GrayFaceOwnerTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Snapshots/MM8DateSchedule.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

// EVT04 bounded variable-bank boundary witness.
//
// Every row runs a declared synthetic original-dialect programme on the existing interactive out01 face through
// an actual click. No shipped quest or reward is represented. Independent native handlers establish low-byte Set,
// wrapping Subtract, Add of the low-byte operand with saturation, and signed full-width Compare against a byte.
// The deliberately nonmutating 0+256 row must still execute exactly one observed event dispatch.
namespace variable_boundaries {

namespace owner = mm8_owner_test;

constexpr int faceEvent = 501;

struct Cell {
    const char *name;
    int raw;            // Original MM8 dialect selector.
    EvtVariable engine; // Literal engine variable the source dialect is expected to decode it to.
    bool decor;
    int index;          // Storage index in the engine bank.
};

// The four EVT-reachable bank ends. Raw 0xE1 is the next selector (autonotes), outside both banks.
constexpr Cell map0{"map0", 0x7D, VAR_MapPersistentVariable_0, false, 0};
constexpr Cell map74{"map74", 0xC7, VAR_MapPersistentVariable_74, false, 74};
constexpr Cell decor0{"decor0", 0xC8, VAR_MapPersistentDecorVariable_0, true, 0};
constexpr Cell decor24{"decor24", 0xE0, VAR_MapPersistentDecorVariable_24, true, 24};
// Declared branch witness inside the explicit map bank, away from both ends.
constexpr Cell branchMarker{"marker37", 0x7D + 37, static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + 37), false, 37};

enum class BankBranch { None, Taken, NotTaken };

struct BankRow {
    const char *id;
    Cell cell;
    EvtOpcode opcode;
    int before;  // Declared pre-value fixture.
    int operand; // Raw uint32 operand, little-endian in the record.
    int after;   // Literal independently verified native expectation for the cell.
    BankBranch branch;
};

constexpr std::array rows = {
    // Native Add truncates the operand before saturating the sum.
    BankRow{"add-map0-254+1", map0, EVENT_Add, 254, 1, 255, BankBranch::None},
    BankRow{"add-map74-200+54", map74, EVENT_Add, 200, 54, 254, BankBranch::None},
    BankRow{"add-map74-200+55", map74, EVENT_Add, 200, 55, 255, BankBranch::None},
    BankRow{"add-map0-200+56", map0, EVENT_Add, 200, 56, 255, BankBranch::None},           // Wrap would give 0.
    BankRow{"add-decor0-0+256", decor0, EVENT_Add, 0, 256, 0, BankBranch::None},           // Full operand would saturate.
    BankRow{"add-decor0-0+257", decor0, EVENT_Add, 0, 257, 1, BankBranch::None},
    BankRow{"add-decor24-250+10", decor24, EVENT_Add, 250, 10, 255, BankBranch::None},     // Wrap would give 4.
    BankRow{"add-decor24-0+254", decor24, EVENT_Add, 0, 254, 254, BankBranch::None},
    // Subtract wraps through zero.
    BankRow{"sub-map0-0-1", map0, EVENT_Subtract, 0, 1, 255, BankBranch::None},            // Clamp would give 0.
    BankRow{"sub-map74-1-1", map74, EVENT_Subtract, 1, 1, 0, BankBranch::None},
    BankRow{"sub-map74-0-255", map74, EVENT_Subtract, 0, 255, 1, BankBranch::None},
    BankRow{"sub-decor0-5-257", decor0, EVENT_Subtract, 5, 257, 4, BankBranch::None},      // Clamp would give 0.
    BankRow{"sub-decor24-3-5", decor24, EVENT_Subtract, 3, 5, 254, BankBranch::None},
    BankRow{"sub-decor24-0-1", decor24, EVENT_Subtract, 0, 1, 255, BankBranch::None},
    // Set keeps the operand's low byte.
    BankRow{"set-map0-255", map0, EVENT_Set, 0, 255, 255, BankBranch::None},
    BankRow{"set-map74-256", map74, EVENT_Set, 7, 256, 0, BankBranch::None},                // Saturation would give 255.
    BankRow{"set-decor0-300", decor0, EVENT_Set, 0, 300, 44, BankBranch::None},
    BankRow{"set-decor24-511", decor24, EVENT_Set, 0, 511, 255, BankBranch::None},
    BankRow{"set-decor24-0", decor24, EVENT_Set, 9, 0, 0, BankBranch::None},
    // Compare branch bounds. The cell is unchanged; only the declared marker records the branch.
    BankRow{"cmp-map74-255>=255", map74, EVENT_Compare, 255, 255, 255, BankBranch::Taken},
    BankRow{"cmp-map74-255>=256", map74, EVENT_Compare, 255, 256, 255, BankBranch::NotTaken}, // Low byte would take it.
    BankRow{"cmp-map0-0>=0", map0, EVENT_Compare, 0, 0, 0, BankBranch::Taken},
    BankRow{"cmp-map0-0>=1", map0, EVENT_Compare, 0, 1, 0, BankBranch::NotTaken},
    BankRow{"cmp-decor24-254>=255", decor24, EVENT_Compare, 254, 255, 254, BankBranch::NotTaken},
    BankRow{"cmp-decor24-255>=255", decor24, EVENT_Compare, 255, 255, 255, BankBranch::Taken},
    BankRow{"cmp-decor0-128>=128", decor0, EVENT_Compare, 128, 128, 128, BankBranch::Taken},  // Signed byte would refuse.
    BankRow{"cmp-decor0-128>=129", decor0, EVENT_Compare, 128, 129, 128, BankBranch::NotTaken},
};

// Mutating arithmetic differs from its prerequisite. The explicit no-change Add still requires actual dispatch.
// Every Compare row observes a marker the fixture cannot pre-supply.
static_assert(std::ranges::all_of(rows, [](const BankRow &row) {
    if (row.opcode == EVENT_Compare)
        return row.before == row.after && row.branch != BankBranch::None && row.cell.index != branchMarker.index;
    return row.branch == BankBranch::None && (row.before != row.after ||
        (row.opcode == EVENT_Add && row.before == 0 && row.operand == 256 && row.after == 0));
}));

constexpr int markerValue(BankBranch branch) {
    return branch == BankBranch::Taken ? 2 : 1;
}

std::string programFor(const BankRow &row) {
    if (row.opcode != EVENT_Compare)
        return owner::variable(faceEvent, 0, row.opcode, row.cell.raw, row.operand) + owner::exit(faceEvent, 1);
    return owner::variable(faceEvent, 0, EVENT_Compare, row.cell.raw, row.operand, 3) +
        owner::variable(faceEvent, 1, EVENT_Set, branchMarker.raw, markerValue(BankBranch::NotTaken)) + owner::exit(faceEvent, 2) +
        owner::variable(faceEvent, 3, EVENT_Set, branchMarker.raw, markerValue(BankBranch::Taken)) + owner::exit(faceEvent, 4);
}

unsigned char &bankByte(const Cell &cell) {
    return cell.decor ? engine->_persistentVariables.decorVars[cell.index] : engine->_persistentVariables.mapVars[cell.index];
}

void expectDecodedSelectors(const BankRow &row) {
    // Literal decode expectations for the declared bytes; the click below uses the same bytes.
    const EvtProgram decoded = EvtProgram::load(Blob::fromString(programFor(row)), GameTitle::MM8);
    const EvtInstruction &first = decoded.instruction(faceEvent, 0);
    EXPECT_EQ(first.opcode, row.opcode);
    EXPECT_EQ(first.data.variable_descr.type, row.cell.engine);
    EXPECT_EQ(first.data.variable_descr.value, row.operand);
    if (row.opcode == EVENT_Compare) {
        EXPECT_EQ(first.target_step, 3);
        EXPECT_EQ(decoded.instruction(faceEvent, 1).data.variable_descr.type, branchMarker.engine);
        EXPECT_EQ(decoded.instruction(faceEvent, 3).data.variable_descr.type, branchMarker.engine);
    }
}

struct BankReceipt {
    MapId map{};
    decltype(Party::_questBits) quests;
    decltype(Party::_autonoteBits) autonotes;
    decltype(Party::mm8AutonoteBits) mm8Autonotes;
    uint32_t gold = 0;
    uint32_t bankGold = 0;
    int food = 0;
    decltype(PartyTimeStruct::CounterEventValues) counters;
    decltype(PartyTimeStruct::HistoryEventTimes) history;
    decltype(PartyTimeStruct::_s_times) eventTimes;
    MM8DateSchedule dates;
    std::vector<size_t> occupied;
    std::vector<Character> roster;
};

BankReceipt captureBankReceipt() {
    BankReceipt result;
    result.map = engine->_currentLoadedMapId;
    result.quests = pParty->_questBits;
    result.autonotes = pParty->_autonoteBits;
    result.mm8Autonotes = pParty->mm8AutonoteBits;
    result.gold = mm8::currencyBits(pParty->uNumGold);
    result.bankGold = mm8::currencyBits(pParty->uNumGoldInBank);
    result.food = pParty->GetFood();
    result.counters = pParty->PartyTimes.CounterEventValues;
    result.history = pParty->PartyTimes.HistoryEventTimes;
    result.eventTimes = pParty->PartyTimes._s_times;
    result.dates = snapshotMM8DateSchedule();
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.occupied.push_back(pParty->pCharacters.rosterIdAt(slot));
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        result.roster.push_back(pParty->pCharacters.rosterAt(roster));
    return result;
}

void expectConserved(const BankReceipt &before) {
    // Everything except the two explicit EVT banks. The live clock is checked separately against the control click.
    EXPECT_EQ(engine->_currentLoadedMapId, before.map);
    EXPECT_EQ(pParty->_questBits, before.quests);
    EXPECT_EQ(pParty->_autonoteBits, before.autonotes);
    EXPECT_EQ(pParty->mm8AutonoteBits, before.mm8Autonotes); // Raw selector 0xE1 follows decor24.
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), before.gold);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGoldInBank), before.bankGold);
    EXPECT_EQ(pParty->GetFood(), before.food);
    EXPECT_EQ(pParty->PartyTimes.CounterEventValues, before.counters);
    EXPECT_EQ(pParty->PartyTimes.HistoryEventTimes, before.history);
    EXPECT_EQ(pParty->PartyTimes._s_times, before.eventTimes);
    EXPECT_EQ(snapshotMM8DateSchedule(), before.dates);
    ASSERT_EQ(pParty->pCharacters.size(), before.occupied.size());
    for (size_t slot = 0; slot < before.occupied.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), before.occupied[slot]);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), before.roster.size());
    for (size_t roster = 0; roster < before.roster.size(); ++roster) {
        SCOPED_TRACE(roster);
        const Character &live = pParty->pCharacters.rosterAt(roster);
        const Character &old = before.roster[roster];
        EXPECT_EQ(live.experience, old.experience);
        EXPECT_EQ(live.classType, old.classType);
        EXPECT_EQ(live._stats, old._stats);
        EXPECT_EQ(live.uSkillPoints, old.uSkillPoints);
        EXPECT_EQ(live._achievedAwardsBits, old._achievedAwardsBits);
        EXPECT_EQ(live._characterEventBits, old._characterEventBits);
        EXPECT_TRUE(mm8::sameQuestInventorySource(live.inventory, old.inventory));
    }
}

GAME_TEST(MM8VariableBoundaries, OriginalDialectMapAndDecorBankEndsFollowNativeArithmeticThroughActualClicks) {
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors));
    // One initialized game: ordinary creation and the authored first-map greeting.
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    // Declared isolation after the complete original map load, so actor AI cannot draw gameplay RNG between rows.
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    engine->config->debug.NoActors.setValue(true);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_TRUE(pParty->hasActiveCharacter()); // MM8 face interaction requires an active member.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);

    const auto originalMap = engine->_persistentVariables.mapVars;
    const auto originalDecor = engine->_persistentVariables.decorVars;
    MM_AT_SCOPE_EXIT(engine->_persistentVariables.mapVars = originalMap; engine->_persistentVariables.decorVars = originalDecor);

    auto *random = application->component<EngineRandomComponent>();
    auto goldTape = tapes.goldWord();
    auto bankTape = tapes.bankGoldWord();
    auto foodTape = tapes.food();
    auto mapTape = tapes.map();
    const uint32_t gold = mm8::currencyBits(pParty->uNumGold);
    const uint32_t bankGold = mm8::currencyBits(pParty->uNumGoldInBank);
    const int food = pParty->GetFood();
    const MapId map = engine->_currentLoadedMapId;

    // Register each declared source so stale original periodic registrations cannot add unrelated dispatch attempts.
    // Compare the party clock with the independently accumulated simulation timer on the same actual input.
    // Absolute platform milliseconds truncate to ticks, so equal frame counts can naturally differ by one tick.
    {
        SCOPED_TRACE("control");
        owner::LocalProgram program(game, owner::exit(faceEvent, 0), true);
        const auto mapBefore = engine->_persistentVariables.mapVars;
        const auto decorBefore = engine->_persistentVariables.decorVars;
        const BankReceipt before = captureBankReceipt();
        const auto rng = random->captureGameplayState();
        const auto revision = mm8EventExecutionRevision();
        const Time start = pParty->GetPlayingTime();
        const Duration simulationStart = gameTimer->time();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, faceEvent));
        test.stopTaping();
        EXPECT_EQ(pParty->GetPlayingTime() - start, gameTimer->time() - simulationStart);
        EXPECT_EQ(mm8EventExecutionRevision(), revision + 1); // Exactly one actual dispatch per click.
        EXPECT_EQ(random->captureGameplayState(), rng);
        EXPECT_EQ(engine->_persistentVariables.mapVars, mapBefore);
        EXPECT_EQ(engine->_persistentVariables.decorVars, decorBefore);
        expectConserved(before);
    }

    for (const BankRow &row : rows) {
        SCOPED_TRACE(row.id);
        expectDecodedSelectors(row);
        owner::LocalProgram program(game, programFor(row), true);
        bankByte(row.cell) = static_cast<unsigned char>(row.before); // Declared pre-value fixture.
        bankByte(branchMarker) = 0;                                      // Declared branch-witness reset.

        auto expectedMap = engine->_persistentVariables.mapVars;
        auto expectedDecor = engine->_persistentVariables.decorVars;
        (row.cell.decor ? expectedDecor[row.cell.index] : expectedMap[row.cell.index]) = static_cast<unsigned char>(row.after);
        if (row.branch != BankBranch::None)
            expectedMap[branchMarker.index] = static_cast<unsigned char>(markerValue(row.branch));

        const BankReceipt before = captureBankReceipt();
        const auto rng = random->captureGameplayState();
        const auto revision = mm8EventExecutionRevision();
        const Time start = pParty->GetPlayingTime();
        const Duration simulationStart = gameTimer->time();
        auto cellTape = tapes.custom([cell = row.cell] { return static_cast<int>(bankByte(cell)); });
        auto markerTape = tapes.custom([] { return static_cast<int>(bankByte(branchMarker)); });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, faceEvent));
        test.stopTaping();

        EXPECT_EQ(mm8EventExecutionRevision(), revision + 1);
        EXPECT_EQ(cellTape, row.before == row.after ? tape(row.before) : tape(row.before, row.after));
        EXPECT_EQ(markerTape, row.branch == BankBranch::None ? tape(0) : tape(0, markerValue(row.branch)));
        // Whole-bank equality: only the row cell and, for Compare, the marker change. Decor 25..124 stay untouched.
        EXPECT_EQ(engine->_persistentVariables.mapVars, expectedMap);
        EXPECT_EQ(engine->_persistentVariables.decorVars, expectedDecor);
        EXPECT_EQ(pParty->GetPlayingTime() - start, gameTimer->time() - simulationStart); // No event-driven clock change.
        EXPECT_EQ(random->captureGameplayState(), rng);           // No gameplay RNG draw.
        expectConserved(before);
    }

    for (size_t index = 25; index < originalDecor.size(); ++index)
        EXPECT_EQ(engine->_persistentVariables.decorVars[index], originalDecor[index]); // Outside EVT reach.
    EXPECT_EQ(goldTape, tape(gold));
    EXPECT_EQ(bankTape, tape(bankGold));
    EXPECT_EQ(foodTape, tape(food));
    EXPECT_EQ(mapTape, tape(map));
}

} // namespace variable_boundaries
