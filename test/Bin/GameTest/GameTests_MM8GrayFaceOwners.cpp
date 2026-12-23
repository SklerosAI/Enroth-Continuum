#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Localization.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Timer.h"
#include "GUI/UI/UIRest.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace owner = mm8_owner_test;

GAME_TEST(MM8GrayFaceResistance, EventWordsReachStatsAndActualFireDamageWithNativeOffControl) {
    const bool oldFix = engine->config->gameplay.FixMM8TemporaryResistance.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TemporaryResistance.setValue(oldFix);
        engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage);
        random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    Character &hero = pParty->pCharacters[0];
    owner::clearBaseResistanceFixture(hero);
    ASSERT_NO_FATAL_FAILURE(owner::applyBonusInput(game));
    owner::expectBonusWords(hero);
    auto text = tapes.drawnTexts(); // One observer registration spans both independent policy samples.
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8TemporaryResistance.setValue(fixed);
        for (int i = 0; i < 7; ++i) {
            const int innate = i == 4 ? 5 : 0; // Native Knight Spirit5, independent of the stored base word.
            EXPECT_EQ(hero.GetActualResistance(owner::schools[i]), innate + (fixed ? 240 + i : 0));
            EXPECT_EQ(hero.GetBaseResistance(owner::schools[i]), innate);
        }
        // The native unused schools remain raw owners; this correction creates no new party damage consumers.
        test.startTaping();
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &draw) {
            return draw.text.starts_with(localization->str(LSTR_FIRE)) &&
                draw.text.find(fixed ? "240" : "\t1000") != std::string::npos && draw.text.ends_with(" / 0\n");
        }));
        test.stopTaping();
        game.goToGame();
        for (DamageType type : {DAMAGE_FIRE, DAMAGE_LIGHT, DAMAGE_DARK, DAMAGE_MAGIC}) {
            SCOPED_TRACE(std::to_underlying(type));
            hero.health = 1000; // Declared incoming-damage fixture, not a naturally acquired maximum.
            hero.timeToRecovery = 0_ticks;
            // Actual clicked EVT ReceiveDamage uses the ordinary character damage/resistance path. Native Luck13
            // gives256 off. Rolls31..34 all exceed29: fixed Fire halves four times. The unused Light/Dark/Magic
            // bonus words stay65535 and do not create new damage consumers.
            owner::LocalProgram damage(game, owner::record(501, 0, EVENT_ReceiveDamage,
                {0, static_cast<int>(std::to_underlying(type)), 0, 1, 0, 0}) + owner::exit(501, 1));
            random->setType(RANDOM_ENGINE_SEQUENTIAL);
            random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 30});
            ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
            EXPECT_EQ(hero.health, fixed && type == DAMAGE_FIRE ? 984 : 744);
            EXPECT_EQ(hero.GetMajorConditionIdx(), CONDITION_GOOD);
            owner::expectBonusWords(hero);
        }
    }
}

GAME_TEST(MM8GrayFaceResistance, UnsignedBonusIsAddedOnceAndRacialMindImmunityReturnsFirst) {
    const bool original = engine->config->gameplay.FixMM8TemporaryResistance.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TemporaryResistance.setValue(original));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    Character &hero = pParty->pCharacters[0];
    owner::clearBaseResistanceFixture(hero);
    engine->config->gameplay.FixMM8TemporaryResistance.setValue(true);
    {
        // Native WORD endpoint through actual Set0/Sub1 input, never signed negative arithmetic in a new owner.
        owner::LocalProgram program(game, owner::variable(501, 0, EVENT_Set, 0x39, 0) +
            owner::variable(501, 1, EVENT_Subtract, 0x39, 1) + owner::exit(501, 2));
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
    }
    EXPECT_EQ(hero.sResFireBonus, -1);
    EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 65535);
    hero.sResFireBase = mm8::resistanceStorage(65535); // Independent base+bonus sum endpoint, no cap added by GF.
    EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 131070);
    for (Class clazz : {CLASS_MM8_VAMPIRE, CLASS_MM8_LICH}) {
        hero.classType = clazz; // Declared native getter fixture; promotion is outside this contract.
        hero.sResMindBase = 17;
        hero.sResMindBonus = mm8::resistanceStorage(65535);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_MIND), 65000);
        engine->config->gameplay.FixMM8TemporaryResistance.setValue(false);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_MIND), 65000);
        engine->config->gameplay.FixMM8TemporaryResistance.setValue(true);
    }
}

GAME_TEST(MM8GrayFaceEvents, FifthCanActStandInKeepsCompareAndTwoRewardsTogetherAcrossRepeatedInput) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix); engine->config->debug.NoActors.setValue(oldActors));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->gameplay.FixInactivePartyEvents.setValue(true);
    ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, true));
    ASSERT_NO_FATAL_FAILURE(owner::recipientInput(game));
    owner::expectRecipient(*pParty, 4);
    ASSERT_NO_FATAL_FAILURE(owner::recipientInput(game));
    owner::expectRecipient(*pParty, 4);
    EXPECT_FALSE(pParty->hasActiveCharacter());
    EXPECT_GT(pParty->pCharacters[4].timeToRecovery, 0_ticks); // CanAct ignores recovery, as the native GF predicate does.
}

GAME_TEST(MM8GrayFaceEvents, AllRecoveringChooseOnceButNativeOffDrawsForEachCommand) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldRandomTargets = engine->config->gameplay.FixMM8RandomEventTargets.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix); engine->config->debug.NoActors.setValue(oldActors);
        engine->config->gameplay.FixMM8RandomEventTargets.setValue(oldRandomTargets);
        random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    engine->config->gameplay.FixMM8RandomEventTargets.setValue(false); // Native-off commands draw a member, the fix hands the leader.
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    // Complete native loading precedes declared AI isolation. NoActors alone does not stop original ambient AI draws.
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    engine->config->debug.NoActors.setValue(true);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, false));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 0});
        ASSERT_NO_FATAL_FAILURE(owner::recipientInput(game));
        EXPECT_EQ(random->captureGameplayState().sequentialState, fixed ? 1u : 3u);
        if (fixed) {
            owner::expectRecipient(*pParty, 1); // One-based sequential draw1 among occupied five.
        } else {
            // Independent sequential oracle: Compare->slot1, Might->slot2, Intellect->slot3. The owner split is the
            // original behavior, deliberately retained by vanilla-off. There is no selected-member mutation.
            for (int slot = 0; slot < 5; ++slot) {
                SCOPED_TRACE(slot);
                EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT], slot == 2 ? 21 : 20);
                EXPECT_EQ(pParty->pCharacters[slot]._stats[ATTRIBUTE_INTELLIGENCE], slot == 3 ? 22 : 20);
            }
        }
        EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_MIGHT], 77);
        EXPECT_EQ(pParty->pCharacters.rosterAt(2)._stats[ATTRIBUTE_INTELLIGENCE], 88);
        EXPECT_FALSE(pParty->hasActiveCharacter());
    }
}

GAME_TEST(MM8GrayFaceEvents, EntryDrawPrecedesRandomGoToBeforeAnyCharacterCommand) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix); engine->config->debug.NoActors.setValue(oldActors);
        random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    // Complete native loading precedes declared AI isolation. NoActors alone does not stop original ambient AI draws.
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    engine->config->debug.NoActors.setValue(true);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, false));
        const std::string source = owner::record(501, 0, EVENT_RandomGoTo, {2, 4, 0, 0, 0, 0}) +
            owner::variable(501, 2, EVENT_Set, 0xC7, 11) + owner::exit(501, 3) +
            owner::variable(501, 4, EVENT_Set, 0xC7, 22) + owner::exit(501, 5);
        owner::LocalProgram program(game, source);
        engine->_persistentVariables.mapVars[74] = 0;
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 0});
        ASSERT_NO_FATAL_FAILURE(owner::pressureInput(game));
        // The port's declared saved RNG endpoint: entry draw1 then branch draw2 fixed; branch draw1 native-off.
        // This pins hook timing, not binary equivalence of Delphi's PRNG and the port's generator algorithm.
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], fixed ? 11 : 22);
        EXPECT_FALSE(pParty->hasActiveCharacter());
    }
}

GAME_TEST(MM8GrayFaceEvents, DeclaredUninterruptedAllIncapacitatedEventFallsBackToFirstOccupiedBody) {
    const bool oldFix = engine->config->gameplay.FixInactivePartyEvents.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixInactivePartyEvents.setValue(oldFix));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->gameplay.FixInactivePartyEvents.setValue(true);
    ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, true));
    owner::LocalProgram program(game, owner::recipientProgram());
    // No ordinary world input is claimed while every body is incapacitated. This narrow uninterrupted executor
    // fixture covers the original GF fallback before handing control back to the world/defeat detector.
    game.runGameRoutine([] {
        for (Character &member : pParty->pCharacters)
            member.conditions.set(CONDITION_SLEEP, pParty->playing_time);
        EvtInterpreter interpreter;
        interpreter.prepare(EvtContext(EVT_SOURCE_MAP, 501));
        EXPECT_EQ(interpreter.execute(0), EVT_TRANSITION_NONE);
        owner::expectRecipient(*pParty, 0);
        for (Character &member : pParty->pCharacters)
            member.conditions.resetAll();
    });
}

GAME_TEST(MM8GrayFaceDefeat, CrossMapCallbackRetainsMutationWithPreWeekVisitTimeAndNativeOffControl) {
    const bool oldFix = engine->config->gameplay.FixMM8DefeatLeaveEvent.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8DefeatLeaveEvent.setValue(oldFix));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(owner::create(game));
        ASSERT_NO_FATAL_FAILURE(enterDeathDungeon(game));
        engine->config->gameplay.FixMM8DefeatLeaveEvent.setValue(fixed);
        pParty->_questBits.reset(static_cast<QuestBit>(93));
        engine->_persistentVariables.mapVars[74] = 0;
        pParty->pCharacters[0].sResFireBonus = 0;
        deathStateFixture();
        const Time earliest = pParty->playing_time;
        owner::LocalProgram program(game, owner::leaveProgram(), true);
        ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
        EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
        expectRevivedOccupied();
        EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, fixed ? 77 : 0);
        ASSERT_TRUE(pMapDeltas.contains("d05.dlv"));
        owner::expectParkedCallback(pMapDeltas.at("d05.dlv"), fixed, earliest, pParty->playing_time);
        EXPECT_FALSE(engine->_pendingTransition);
    }
}

GAME_TEST(MM8GrayFaceDefeat, SameMapDoesNotInvokeLeaveAndNestedNativeTransitionOwnsDestination) {
    const bool oldFix = engine->config->gameplay.FixMM8DefeatLeaveEvent.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8DefeatLeaveEvent.setValue(oldFix));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->gameplay.FixMM8DefeatLeaveEvent.setValue(true);
    pParty->_questBits.reset(static_cast<QuestBit>(93));
    engine->_persistentVariables.mapVars[74] = 0;
    pParty->pCharacters[0].sResFireBonus = 0;
    deathStateFixture();
    {
        owner::LocalProgram program(game, owner::leaveProgram(), true);
        ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 0);
        EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 0);
        expectRevivedOccupied();
    }
    ASSERT_NO_FATAL_FAILURE(enterDeathDungeon(game));
    engine->_persistentVariables.mapVars[74] = 0;
    // The callback's real native MoveToMap starts an independent transition. No callback injection or direct
    // PrepareWorld is used: the stale defeat must not overwrite out02 with its original out01 tail.
    owner::LocalProgram program(game, owner::leaveProgram(true), true);
    ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
    EXPECT_EQ(pParty->uNumDeaths, 2);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    EXPECT_FALSE(engine->_pendingTransition);
}
