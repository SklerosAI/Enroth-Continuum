#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8GrayFaceOwnerTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIGame.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/ScopeGuard.h"

// EVT-03/EVT-06 actual-input candidates: event recipients on both sides of an MM8 Question (opcode 26) yield.
//
// Current source contract asserted here, not a policy choice made by this file:
// - EvtInterpreter::execute resets the recipient on every entry, including a continuation resume. It sets
//   `_who = resolveTarget(CHOOSE_ACTIVE)`, clears `_activeStandIn` and redraws the MM8 no-active stand-in when
//   FixInactivePartyEvents is on (src/Engine/Evt/EvtInterpreter.cpp execute()).
// - A map-source MM8 answer or cancel resumes through releaseBranchlessDialogue -> runEvent(context, step), which uses a
//   fresh EvtInterpreter. Success resumes at the instruction's target step and incorrect/cancel at step + 1.
// The independently byte-verified original processor/opener/closer chain re-enters with a fresh selector after a
// Question. This is native behavior, not a blanket recipient-retention repair. Exact clips remain private on SSD.
//
// Strings: the prompt (NPC text 1) and both answers (two appended current-map strings) are explicit declared fixtures,
// restored afterwards. They represent no authored story or campaign question. The event script is a declared mod-EVT
// fixture on the existing interactive out01 face 501 (MM8GrayFaceOwnerTestHelpers.h). Retained roster bodies
// {0, 7, 12, 28, 49} in noncontiguous occupied positions are declared prerequisites, not acquisition claims.

namespace owner = mm8_owner_test;

namespace {

// Native MM8 ForPlayer operand bytes (src/Engine/Evt/MM8EvtDialect.cpp mm8EvtTarget): 0..4 fixed slots, 5 party.
constexpr int nativeFourthSlotSelector = 3;
constexpr int nativePartySelector = 5;

constexpr int mightVariable = 0x20;     // Same raw stat words as owner::recipientProgram/expectRecipient.
constexpr int intellectVariable = 0x21;
constexpr int branchMarkerVariable = 0xC7; // Map variable 74, the owner helpers' declared fixture word.
constexpr int incorrectMarker = 11;
constexpr int successMarker = 22;

constexpr std::string_view promptFixture = "Recipient question fixture?";

std::string questionRecord(int step, int prompt, int first, int second, int successStep) {
    // MM8 Question layout shared with MM6: three little-endian 32-bit words, then the success step byte
    // (src/Engine/Evt/EvtInstruction.cpp EVENT_InputString). Framing matches owner::record.
    std::string bytes;
    for (int value : {13 + 4, 501 & 255, 501 >> 8, step, static_cast<int>(std::to_underlying(EVENT_InputString))})
        bytes.push_back(static_cast<char>(value));
    for (int word : {prompt, first, second})
        for (int shift : {0, 8, 16, 24})
            bytes.push_back(static_cast<char>((static_cast<uint32_t>(word) >> shift) & 255));
    bytes.push_back(static_cast<char>(successStep));
    return bytes;
}

// Pre-question Might +1, Question, then each branch adds Intellect +2 and writes its own marker. Both branches use
// the same recipient-visible effect, so the marker alone identifies the branch and the stat identifies the recipient.
std::string questionRecipientProgram(std::optional<int> selector, int firstAnswer) {
    std::string source;
    int step = 0;
    if (selector)
        source += owner::record(501, step++, EVENT_ForPartyMember, {*selector});
    const int base = step;
    source += owner::variable(501, base + 0, EVENT_Add, mightVariable, 1);
    source += questionRecord(base + 1, 1, firstAnswer, firstAnswer + 1, base + 5);
    source += owner::variable(501, base + 2, EVENT_Add, intellectVariable, 2);
    source += owner::variable(501, base + 3, EVENT_Set, branchMarkerVariable, incorrectMarker);
    source += owner::exit(501, base + 4);
    source += owner::variable(501, base + 5, EVENT_Add, intellectVariable, 2);
    source += owner::variable(501, base + 6, EVENT_Set, branchMarkerVariable, successMarker);
    source += owner::exit(501, base + 7);
    return source;
}

class QuestionStringsFixture {
 public:
    QuestionStringsFixture() :
        _strings(engine->_levelStrings), _prompt(pNPCTopics[0].pText), _marker(engine->_persistentVariables.mapVars[74]) {
        firstAnswer = static_cast<int>(engine->_levelStrings.size());
        engine->_levelStrings.push_back("ALPHA");
        engine->_levelStrings.push_back("beta");
        pNPCTopics[0].pText = std::string(promptFixture);
    }

    ~QuestionStringsFixture() {
        // Failure cleanup only: never run an unfinished fixture continuation (same policy as MM8Questions).
        if (pGUIWindow_BranchlessDialogue) {
            pGUIWindow_BranchlessDialogue.reset();
            current_screen_type = SCREEN_GAME;
            animTimer->setPaused(false);
            gameTimer->setPaused(false);
        }
        engine->_levelStrings = _strings;
        pNPCTopics[0].pText = _prompt;
        engine->_persistentVariables.mapVars[74] = _marker;
    }

    int firstAnswer = 0;

 private:
    std::vector<std::string> _strings;
    std::remove_cvref_t<decltype(pNPCTopics[0].pText)> _prompt;
    std::remove_cvref_t<decltype(engine->_persistentVariables.mapVars[74])> _marker;
};

void expectPendingFixtureQuestion(EngineController &game) {
    for (int frame = 0; frame < 4 && current_screen_type != SCREEN_BRANCHLESS_NPC_DIALOG; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
    ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
    const MM8QuestionDialogue *question = pGUIWindow_BranchlessDialogue->mm8Question();
    ASSERT_NE(question, nullptr);
    EXPECT_EQ(question->question, promptFixture);
    EXPECT_EQ(question->answer1, "ALPHA");
    EXPECT_EQ(question->answer2, "beta");
}

void typeAnswer(EngineController &game, std::string_view text) {
    for (char c : text) {
        ASSERT_TRUE(c >= 'a' && c <= 'z');
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_A) + c - 'a'));
    }
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG); // Typing alone never resumes either branch.
}

void finishQuestion(EngineController &game, PlatformKey key) {
    game.pressAndReleaseKey(key);
    game.tick(2);
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

constexpr std::array<size_t, 5> occupiedRoster = {0, 7, 12, 28, 49};

void prepareSelectedPartyFixture(EngineController &game) {
    game.runGameRoutine([] {
        // Declared prerequisite: retained native bodies occupy all five positions, none recovering, so ordinary
        // digit-key selection can choose a non-first active member. Acquisition and recovery history are not claimed.
        pParty->pCharacters.setActiveRosterIds(occupiedRoster);
        for (int slot = 0; slot < 5; ++slot) {
            Character &member = pParty->pCharacters[slot];
            member.conditions.resetAll();
            member.health = member.GetMaxHealth();
            member.timeToRecovery = 0_ticks;
            GameUI_ReloadPlayerPortraits(slot, member.uCurrentFace);
        }
    });
}

void resetRecipientStats() {
    // Declared per-input stat baseline so each input has an exact independent expectation.
    for (int slot = 0; slot < 5; ++slot) {
        pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT] = 20;
        pParty->pCharacters[slot]._stats[ATTRIBUTE_INTELLIGENCE] = 20;
    }
    pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_MIGHT] = 77; // Inactive retained body canary.
    pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_INTELLIGENCE] = 88;
    engine->_persistentVariables.mapVars[74] = 0;
}

void expectStats(const std::array<int, 5> &might, const std::array<int, 5> &intellect) {
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT], might[slot]);
        EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_INTELLIGENCE], intellect[slot]);
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_MIGHT], 77);
    EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_INTELLIGENCE], 88);
}

} // namespace

// One initialization, two ordinary inputs:
//  A) fixed fourth-slot selector before the Question, correct typed answer;
//  B) whole-party selector before the Question, Escape cancel.
// The active member (second position) is chosen by the ordinary digit key. Pre-question effects must follow the
// explicit selector. After answer/cancel, current source resumes with the active recipient, so the post-question
// effect lands on the active member only. Independent original-function proof establishes fresh selection across the yield.
GAME_TEST(MM8QuestionRecipients, ExplicitAndPartySelectorsBeforeAQuestionResumeOnTheKeySelectedActiveMember) {
    testing::Test::RecordProperty("initialized_games", 1);
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true); // Declared AI isolation after complete original map load.
    ASSERT_NO_FATAL_FAILURE(prepareSelectedPartyFixture(game));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    QuestionStringsFixture strings;

    {
        SCOPED_TRACE("fixed fourth selector, correct answer");
        resetRecipientStats();
        owner::LocalProgram program(game, questionRecipientProgram(nativeFourthSlotSelector, strings.firstAnswer));
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
        ASSERT_NO_FATAL_FAILURE(expectPendingFixtureQuestion(game));
        // Pending: only the explicitly selected fourth member has its pre-question effect; no branch has run.
        expectStats({20, 20, 20, 21, 20}, {20, 20, 20, 20, 20});
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 0);
        ASSERT_NO_FATAL_FAILURE(typeAnswer(game, "alpha"));
        ASSERT_NO_FATAL_FAILURE(finishQuestion(game, PlatformKey::KEY_RETURN));
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], successMarker);
        // Current execute-entry reset: the resumed suffix targets the key-selected active member, not the fourth.
        expectStats({20, 20, 20, 21, 20}, {20, 22, 20, 20, 20});
        game.tick(2);
        expectStats({20, 20, 20, 21, 20}, {20, 22, 20, 20, 20}); // No replay of either branch.
        EXPECT_EQ(pParty->activeCharacterIndex(), 1);
    }

    {
        SCOPED_TRACE("party selector, Escape cancel");
        resetRecipientStats();
        owner::LocalProgram program(game, questionRecipientProgram(nativePartySelector, strings.firstAnswer));
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
        ASSERT_NO_FATAL_FAILURE(expectPendingFixtureQuestion(game));
        expectStats({21, 21, 21, 21, 21}, {20, 20, 20, 20, 20});
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 0);
        ASSERT_NO_FATAL_FAILURE(typeAnswer(game, "alpha")); // A matching typed answer is discarded by Escape.
        ASSERT_NO_FATAL_FAILURE(finishQuestion(game, PlatformKey::KEY_ESCAPE));
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], incorrectMarker);
        // Cancel resumes the incorrect branch, also with the active recipient rather than the whole party.
        expectStats({21, 21, 21, 21, 21}, {20, 22, 20, 20, 20});
        game.tick(2);
        expectStats({21, 21, 21, 21, 21}, {20, 22, 20, 20, 20});
        EXPECT_EQ(pParty->activeCharacterIndex(), 1);
    }
}

// One initialization, two ordinary movement inputs with no active member and FixInactivePartyEvents on. Only the
// fifth occupied member can act (owner::prepareRecipientFixture), so the stand-in drawn at the first entry and the
// one redrawn at the resume entry are both the fifth member. The inactive retained body stays untouched. This does
// not distinguish retaining one draw from redrawing among several CanAct members. That remains a parent gap.
GAME_TEST(MM8QuestionRecipients, ImplicitNoActiveStandInOwnsBothSidesOfAQuestionWithoutTouchingRetainedBodies) {
    testing::Test::RecordProperty("initialized_games", 1);
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix);
        engine->config->debug.NoActors.setValue(oldActors));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->gameplay.FixInactivePartyEvents.setValue(true);
    QuestionStringsFixture strings;

    for (const bool cancel : {false, true}) {
        SCOPED_TRACE(cancel ? "Escape cancel" : "correct answer");
        ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, true));
        engine->_persistentVariables.mapVars[74] = 0;
        owner::LocalProgram program(game, questionRecipientProgram(std::nullopt, strings.firstAnswer));
        ASSERT_FALSE(pParty->hasActiveCharacter());
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game)); // Ordinary forward movement; no click guard bypass.
        ASSERT_NO_FATAL_FAILURE(expectPendingFixtureQuestion(game));
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(slot);
            EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT], slot == 4 ? 21 : 20);
            EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_INTELLIGENCE], 20);
        }
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 0);
        // The second declared alternative; with Escape the matching text is discarded.
        ASSERT_NO_FATAL_FAILURE(typeAnswer(game, "beta"));
        ASSERT_NO_FATAL_FAILURE(finishQuestion(game, cancel ? PlatformKey::KEY_ESCAPE : PlatformKey::KEY_RETURN));
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], cancel ? incorrectMarker : successMarker);
        owner::expectRecipient(*pParty, 4); // Might21/Intellect22 on the fifth only; retained roster 2 at 77/88.
        EXPECT_FALSE(pParty->hasActiveCharacter());
        game.tick(2);
        owner::expectRecipient(*pParty, 4);
    }
}

namespace {
class SelectorDraws final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi == 5 ? 3 : 0; }
    int peek(int hi) const override { return hi == 5 ? 3 : 0; }
    void seed(int) override {}
};

void prepareTwoCandidates(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, false));
    for (int slot = 0; slot < 5; ++slot) {
        auto &member = pParty->pCharacters[slot];
        if (slot != 0 && slot != 4)
            member.conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
        member.health = 1000;
    }
    ASSERT_FALSE(pParty->hasActiveCharacter()); // All occupied positions have long recovery, even those that CanAct.
    ASSERT_TRUE(pParty->pCharacters[0].CanAct());
    ASSERT_TRUE(pParty->pCharacters[4].CanAct());
    ASSERT_FALSE(pParty->pCharacters[3].CanAct());
}
} // namespace

GAME_TEST(MM8QuestionRecipients, MultipleCanActCandidatesAreReselectedOnResumeAndExplicitRandomDrawsAmongThem) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldRandom = engine->config->gameplay.FixMM8RandomEventTargets.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix);
        engine->config->gameplay.FixMM8RandomEventTargets.setValue(oldRandom);
        engine->config->debug.NoActors.setValue(oldActors));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    QuestionStringsFixture strings;
    int rows = 0;
    for (bool fixed : {false, true}) {
        for (bool explicitRandom : {false, true}) {
            SCOPED_TRACE(fmt::format("fixed{} explicitRandom{}", fixed, explicitRandom));
            engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
            engine->config->gameplay.FixMM8RandomEventTargets.setValue(fixed);
            ASSERT_NO_FATAL_FAILURE(prepareTwoCandidates(game));
            resetRecipientStats();
            owner::LocalProgram program(game, questionRecipientProgram(explicitRandom ? std::optional<int>(6) : std::nullopt, strings.firstAnswer));
            SelectorDraws draws;
            RandomEngine *previous = grng;
            ScopeGuard restore([&] { grng = previous; });
            grng = &draws; // Two-candidate draw chooses first; native random among all five chooses sleeping slot3.
            ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game));
            ASSERT_NO_FATAL_FAILURE(expectPendingFixtureQuestion(game));
            const int beforeSlot = fixed ? 0 : 3;
            std::array<int, 5> might = {20, 20, 20, 20, 20};
            might[beforeSlot] = 21;
            expectStats(might, {20, 20, 20, 20, 20});
            // Declared modal-world prerequisite change: CanAct candidates change from positions0/4 to1/4 while
            // the question is paused. No selection, event, continuation or random result is directly dispatched.
            pParty->pCharacters[0].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
            pParty->pCharacters[1].conditions.reset(CONDITION_SLEEP);
            pParty->setActiveCharacterIndex(-1);
            ASSERT_TRUE(pParty->pCharacters[1].CanAct());
            ASSERT_TRUE(pParty->pCharacters[4].CanAct());
            ASSERT_FALSE(pParty->pCharacters[0].CanAct());
            ASSERT_NO_FATAL_FAILURE(typeAnswer(game, "beta"));
            ASSERT_NO_FATAL_FAILURE(finishQuestion(game, PlatformKey::KEY_RETURN));
            std::array<int, 5> intellect = {20, 20, 20, 20, 20};
            intellect[fixed ? 1 : 3] = 22; // Resume always re-enters implicit policy; the earlier raw6 is not retained.
            expectStats(might, intellect);
            EXPECT_EQ(engine->_persistentVariables.mapVars[74], successMarker);
            game.tick(2);
            expectStats(might, intellect);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_question_selector_reentry_rows", rows);
}

GAME_TEST(MM8QuestionRecipients, ShowFaceAndReceiveDamageUseTheirOwnFixedAndActiveOperandsRatherThanInheritedForPartyMember) {
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    ASSERT_NO_FATAL_FAILURE(prepareSelectedPartyFixture(game));
    int rows = 0;
    for (int operand : {0, 7}) {
        for (bool face : {false, true}) {
            SCOPED_TRACE(fmt::format("operand{} face{}", operand, face));
            for (int slot = 0; slot < 5; ++slot) {
                auto &member = pParty->pCharacters[slot];
                member.conditions.resetAll();
                member.timeToRecovery = 0_ticks;
                member.health = 1000;
                member.portrait = PORTRAIT_NORMAL;
                member.portraitTimePassed = 0_ticks;
                member.portraitTimeLength = Duration::fromHours(1);
            }
            game.goToGame();
            if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1) {
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
                game.tick();
            } // Selecting the already-active portrait opens inspection instead of dispatching a later world click.
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            ASSERT_EQ(pParty->activeCharacterIndex(), 1);
            engine->_persistentVariables.mapVars[74] = 0;
            std::string bytes = owner::record(501, 0, EVENT_ForPartyMember, {4}); // Deliberately different fifth slot.
            bytes += face ? owner::record(501, 1, EVENT_ShowFace, {operand, static_cast<int>(PORTRAIT_SMILE)}) :
                owner::record(501, 1, EVENT_ReceiveDamage, {operand, static_cast<int>(DAMAGE_ENERGY), 64, 0, 0, 0});
            bytes += owner::variable(501, 2, EVENT_Set, branchMarkerVariable, rows + 1);
            bytes += owner::exit(501, 3);
            owner::LocalProgram program(game, bytes);
            ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
            ASSERT_EQ(engine->_persistentVariables.mapVars[74], rows + 1); // Require actual dispatch for every row.
            const int recipient = operand == 0 ? 0 : 1;
            for (int slot = 0; slot < 5; ++slot) {
                SCOPED_TRACE(slot);
                EXPECT_EQ(pParty->pCharacters[slot].health, 1000 - (!face && slot == recipient ? 64 : 0));
                if (face)
                    EXPECT_EQ(pParty->pCharacters[slot].portrait, slot == recipient ? PORTRAIT_SMILE : PORTRAIT_NORMAL);
            }
            ++rows;
        }
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_own_operand_rows", rows);
}

GAME_TEST(MM8QuestionRecipients, NativeOffReceiveDamageActiveZeroReturnsWithoutBorrowingTheVariableRandomFallback) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldRandom = engine->config->gameplay.FixMM8RandomEventTargets.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix);
        engine->config->gameplay.FixMM8RandomEventTargets.setValue(oldRandom);
        engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    engine->config->gameplay.FixInactivePartyEvents.setValue(false);
    engine->config->gameplay.FixMM8RandomEventTargets.setValue(false);
    int rows = 0;
    for (int operand : {6, 7}) {
        SCOPED_TRACE(operand);
        ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, true));
        for (auto &member : pParty->pCharacters)
            member.health = 1000;
        ASSERT_FALSE(pParty->hasActiveCharacter());
        owner::LocalProgram program(game, owner::record(501, 0, EVENT_ForPartyMember, {4}) +
            owner::record(501, 1, EVENT_ReceiveDamage, {operand, static_cast<int>(DAMAGE_ENERGY), 64, 0, 0, 0}) + owner::exit(501, 2));
        SelectorDraws draws;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &draws;
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game));
        for (int slot = 0; slot < 5; ++slot) {
            // Byte-verified original445C2C..445D36: raw7+active0 exits; raw6 chooses among all occupied positions.
            EXPECT_EQ(pParty->pCharacters[slot].health, 1000 - (operand == 6 && slot == 3 ? 64 : 0));
        }
        ++rows;
    }
    EXPECT_EQ(rows, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_off_damage_fallback_rows", rows);
}

GAME_TEST(MM8QuestionRecipients, PortraitClickDuringAQuestionPicksTheMemberTheAnswerResumesOn) {
    // A portrait click while a question waited made a sleeping member active, and the answer acted on them. A click picks
    // a member who can act, also one who is still recovering from an action, and a digit key only types into the answer.
    enum class Member { MEMBER_READY, MEMBER_RECOVERING, MEMBER_ASLEEP };
    using enum Member;
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(prepareSelectedPartyFixture(game));
    QuestionStringsFixture strings;
    for (Member member : {MEMBER_READY, MEMBER_RECOVERING, MEMBER_ASLEEP}) {
        SCOPED_TRACE(std::to_underlying(member));
        const bool asleep = member == MEMBER_ASLEEP;
        if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1) {
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
            game.tick();
        } // Selecting the already-active portrait opens inspection.
        ASSERT_EQ(pParty->activeCharacterIndex(), 1);
        const Duration recovery = member == MEMBER_RECOVERING ? Duration::fromMinutes(10) : 0_ticks; // Outlasts the walk to the face.
        pParty->pCharacters[3].timeToRecovery = recovery; // Recovery fixture, the test is about the click.
        if (asleep)
            pParty->pCharacters[3].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime()); // Condition fixture, the test is about the click.
        resetRecipientStats();
        owner::LocalProgram program(game, questionRecipientProgram(std::nullopt, strings.firstAnswer));

        auto activeTape = tapes.activeCharacterIndex();
        auto answerTape = tapes.custom([] { return pGUIWindow_BranchlessDialogue ? keyboardInputHandler->GetTextInput() : std::string(); });
        auto mightTape = charTapes.custom([](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
        auto intellectTape = charTapes.custom([](const Character &character) { return character._stats[ATTRIBUTE_INTELLIGENCE]; });
        auto markerTape = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[74]); });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
        ASSERT_NO_FATAL_FAILURE(expectPendingFixtureQuestion(game));
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
        game.tick();
        ASSERT_EQ(pParty->pCharacters[3].timeToRecovery > 0_ticks, member == MEMBER_RECOVERING);
        game.pressGuiButton("Game_Character4");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(typeAnswer(game, "alpha"));
        ASSERT_NO_FATAL_FAILURE(finishQuestion(game, PlatformKey::KEY_RETURN));
        test.stopTaping();

        EXPECT_EQ(activeTape, asleep ? tape(1) : tape(1, 3));
        EXPECT_EQ(answerTape, tape<std::string>("", "4", "", "alpha", ""));
        EXPECT_EQ(mightTape, tape({20, 20, 20, 20, 20}, {20, 21, 20, 20, 20}));
        EXPECT_EQ(intellectTape, asleep ? tape({20, 20, 20, 20, 20}, {20, 22, 20, 20, 20}) : tape({20, 20, 20, 20, 20}, {20, 20, 20, 22, 20}));
        EXPECT_EQ(markerTape, tape(0, successMarker));
    }
}
