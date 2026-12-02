#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8ClassFormIdentity.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8DateSchedule.h"
#include "Engine/Tables/AutonoteTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Memory/Blob.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
}

static int decorationAt(Vec3f position) {
    for (size_t i = 0; i < pLevelDecorations.size(); i++)
        if (pLevelDecorations[i].vPosition == position)
            return i;
    throw Exception("No decoration at ({}, {}, {})", position.x, position.y, position.z);
}

static void clickDecoration(EngineController &game, int decoration) {
    game.pointMouseAtDecoration(decoration);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

GAME_TEST(MM8Events, DecorationRaisesAStatOnce) {
    // Clicking one of MM8's stat-raising decorations did nothing, and the ChangeEvent that empties it threw.
    createHero(game);
    const Vec3f decorationPos(3744, 14632, 544);
    const int decoration = decorationAt(decorationPos);
    const int firstEvent = decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[decoration].eventVarId]);
    ASSERT_GE(firstEvent, 269); // 268 does nothing, 269 to 275 each raise one base stat by 2 and switch to 268.
    ASSERT_LE(firstEvent, 275);
    game.teleportTo(engine->_currentLoadedMapId, decorationPos - Vec3f(300, 0, 0), 0);
    game.tick();

    auto statsTape = charTapes.custom(0, [](const Character &character) {
        int total = 0;
        for (Attribute stat : allStatAttributes())
            total += character._stats[stat];
        return total;
    });
    test.startTaping();
    clickDecoration(game, decoration);
    clickDecoration(game, decoration);
    test.stopTaping();

    EXPECT_EQ(statsTape.delta(), 2);
}

GAME_TEST(MM8Events, PalmTreeDropsReagent) {
    // MM8's SummonItem threw, so the palm tree next to the starting point dropped nothing.
    createHero(game);
    pParty->pCharacters[0].setSkillValue(SKILL_REPAIR, CombinedSkillValue(3, MASTERY_NOVICE)); // The palm tree checks MM8 skill 26.
    const Vec3f palmPos(3896, 8080, 544);
    const int palm = decorationAt(palmPos);
    game.teleportTo(engine->_currentLoadedMapId, palmPos - Vec3f(300, 0, 0), 0);
    game.tick();

    auto reagentsTape = tapes.custom([] {
        return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
            const int item = std::to_underlying(object.containing_item.itemId);
            return (item == 200 || item == 205 || item == 210 || item == 215 || item == 220) && object.containing_item.IsIdentified();
        });
    });
    auto qbitTape = tapes.questBit(static_cast<QuestBit>(270));
    test.startTaping();
    clickDecoration(game, palm);
    test.stopTaping();

    EXPECT_EQ(reagentsTape.delta(), 1);
    EXPECT_EQ(qbitTape, tape(false, true));
}

GAME_TEST(MM8Events, RecruitTakesSecondSlot) {
    // Adding a roster index to MM8's "Players" variable threw instead of recruiting the character. No shipped script
    // adds to it, so the test runs the instruction itself, then opens the Dagger Wound chest that checks the recruit.
    createHero(game);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.tick();

    auto sizeTape = tapes.custom([] { return static_cast<int>(pParty->pCharacters.size()); });
    auto qbitTape = tapes.questBit(static_cast<QuestBit>(402));
    auto chestTape = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });
    test.startTaping();

    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();

    EvtInterpreter interpreter;
    EvtInstruction recruit(EVENT_Add);
    recruit.data.variable_descr.type = VAR_MM8_Players;
    recruit.data.variable_descr.value = 2;
    EXPECT_EQ(interpreter.executeInstruction(recruit).type, EVT_FLOW_NEXT);
    game.tick();

    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    test.stopTaping();

    EXPECT_EQ(sizeTape, tape(1, 2));
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 2);
    EXPECT_EQ(qbitTape, tape(false, true));
    EXPECT_EQ(chestTape, tape(-1, 0, -1, 3));
}

GAME_TEST(MM8Autonotes, HighNotesAreAwardedComparedListedAndRemoved) {
    createHero(game);
    ASSERT_FALSE(pAutonoteTxt[295].pText.empty());
    EvtInterpreter interpreter;
    const auto instruction = [](EvtOpcode opcode, int note) {
        EvtInstruction result(opcode);
        result.data.variable_descr.type = VAR_AutoNotes;
        result.data.variable_descr.value = note;
        result.target_step = 17;
        return result;
    };
    for (int note : {209, 295, 300}) {
        EXPECT_TRUE(isEvtVariableValueValid(EVENT_Set, VAR_AutoNotes, note));
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Set, note)).type, EVT_FLOW_NEXT);
        EXPECT_TRUE(pParty->hasAutonote(note));
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Compare, note)).type, EVT_FLOW_JUMP);
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Subtract, note)).type, EVT_FLOW_NEXT);
        EXPECT_FALSE(pParty->hasAutonote(note));
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Add, note)).type, EVT_FLOW_NEXT);
        EXPECT_TRUE(pParty->hasAutonote(note));
    }
    EXPECT_FALSE(isEvtVariableValueValid(EVENT_Set, VAR_AutoNotes, 0));
    EXPECT_FALSE(isEvtVariableValueValid(EVENT_Set, VAR_AutoNotes, 301));
    EXPECT_EQ(pParty->_autonoteBits, (IndexedBitset<1, 208>()));

    auto textTape = tapes.allGUIWindowsText();
    autonoteBookDisplayType = pAutonoteTxt[295].eType;
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(textTape.back(), [](const std::string &text) {
        return text.find(pAutonoteTxt[295].pText) != std::string::npos;
    }));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    test.stopTaping();
    for (int note : {209, 295, 300}) {
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Subtract, note)).type, EVT_FLOW_NEXT);
        EXPECT_FALSE(pParty->hasAutonote(note));
        EXPECT_EQ(interpreter.executeInstruction(instruction(EVENT_Compare, note)).type, EVT_FLOW_NEXT);
    }
}

static std::string dateEventRecord(int eventId, int step, EvtOpcode opcode, std::initializer_list<int> payload) {
    std::string bytes;
    for (int value : {static_cast<int>(payload.size()) + 4, eventId & 255, eventId >> 8, step, static_cast<int>(std::to_underlying(opcode))})
        bytes.push_back(static_cast<char>(value));
    for (int value : payload)
        bytes.push_back(static_cast<char>(value));
    return bytes;
}

GAME_TEST(MM8Events, DateBankRegistersInSourceOrderAndInputEnablesRetainedTimer) {
    createHero(game);
    const auto originalProgram = engine->_localEventMap;
    const auto originalDates = snapshotMM8DateSchedule();
    const Time originalTime = pParty->GetPlayingTime();
    const bool originalPause = gameTimer->isPaused();
    ScopeGuard restore([&] {
        onMapLeave();
        engine->_localEventMap = originalProgram;
        restoreMM8DateSchedule(originalDates);
        pParty->playing_time = originalTime;
        gameTimer->setPaused(originalPause);
    });
    // No vanilla MM8 file uses these opcodes. This synthetic source exercises the actual decoder and dispatcher.
    // The first reload callback sorts BEFORE the date event numerically, but follows it in native file order.
    const std::string source = dateEventRecord(500, 0, EVENT_OnDateTimer, {62, 1, 0, 0, 0, 0, 0, 1}) +
        dateEventRecord(100, 0, EVENT_OnMapReload, {0}) +
        dateEventRecord(100, 1, EVENT_EnableDateTimer, {0x3D, 1, 0}) + dateEventRecord(100, 2, EVENT_Exit, {0}) +
        dateEventRecord(500, 1, EVENT_Add, {0x7D, 0, 1, 0, 0, 0}) +
        dateEventRecord(500, 2, EVENT_EnableDateTimer, {0x3D, 0, 1}) + dateEventRecord(500, 3, EVENT_Exit, {0}) +
        dateEventRecord(600, 0, EVENT_EnableDateTimer, {0x3D, 1, 0}) + dateEventRecord(600, 1, EVENT_Exit, {0});
    game.runGameRoutine([&] {
        onMapLeave();
        resetMM8DateSchedule();
        engine->_localEventMap = EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
        pParty->playing_time = Time::fromSeconds(61);
        engine->_persistentVariables.mapVars[0] = 0;
        onMapLoad();
    });
    auto dates = snapshotMM8DateSchedule();
    ASSERT_EQ(dates.count, 1);
    EXPECT_EQ(dates.records[0].id, 0x3D3Eu);
    EXPECT_EQ(dates.records[0].enabled, 1);
    EXPECT_EQ(dates.records[0].triggerStep, 0u);
    game.runGameRoutine([] {
        gameTimer->setPaused(true);
        pParty->playing_time += Duration::fromSeconds(31);
        onTimer();
    });
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0); // Paused clocks do not poll or consume a due row.
    game.runGameRoutine([] { gameTimer->setPaused(false); onTimer(); });
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
    ASSERT_EQ(snapshotMM8DateSchedule().records[0].enabled, 0); // Callback disables itself through real opcode62.
    const auto saved = snapshotMM8DateSchedule();
    Blob bytes;
    serialize(saved, &bytes);
    resetMM8DateSchedule();
    MM8DateSchedule reloaded;
    deserialize(bytes, &reloaded);
    restoreMM8DateSchedule(reloaded);
    EXPECT_EQ(snapshotMM8DateSchedule(), saved);
    game.runGameRoutine([] { onMapLeave(); onMapLoad(); });
    dates = snapshotMM8DateSchedule();
    ASSERT_EQ(dates.count, 2); // Ordinary map setup appends; it must never clear this persistent owner.
    EXPECT_EQ(dates.records[0].enabled, 1);
    EXPECT_EQ(dates.records[1].enabled, 0); // First-match enable does not affect the appended duplicate.
    enableMM8DateTimer(0x3D3E, false);

    const Vec3f decorationPos(3744, 14632, 544);
    const int decoration = decorationAt(decorationPos);
    pLevelDecorations[decoration].uEventID = 600;
    game.teleportTo(engine->_currentLoadedMapId, decorationPos - Vec3f(300, 0, 0), 0);
    clickDecoration(game, decoration);
    ASSERT_EQ(snapshotMM8DateSchedule().records[0].enabled, 1);
    game.runGameRoutine([] { pParty->playing_time += Duration::fromSeconds(31); onTimer(); });
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 2);
    EXPECT_EQ(snapshotMM8DateSchedule().records[0].enabled, 0);
    EXPECT_EQ(snapshotMM8DateSchedule().records[1].enabled, 0);
    const auto before = snapshotMM8DateSchedule();
    auto invalid = before;
    invalid.records[1].enabled = 1;
    invalid.records[1].eventId = UINT32_MAX;
    EXPECT_THROW(restoreMM8DateSchedule(invalid), Exception);
    EXPECT_EQ(snapshotMM8DateSchedule(), before);
    EXPECT_THROW(enableMM8DateTimer(0x3DFF, true), Exception);
    EXPECT_EQ(snapshotMM8DateSchedule(), before);
}

static EvtInstruction classEventInstruction(EvtOpcode opcode, int nativeDestination) {
    EvtInstruction instruction(opcode);
    instruction.data.variable_descr.type = VAR_Class;
    instruction.data.variable_descr.value = std::to_underlying(*mm8::engineClass(nativeDestination));
    instruction.target_step = 17;
    return instruction;
}

static void selectClassEventTarget(EvtInterpreter *interpreter, EvtTargetCharacter target) {
    EvtInstruction selection(EVENT_ForPartyMember);
    selection.who = target;
    EXPECT_EQ(interpreter->executeInstruction(selection).type, EVT_FLOW_NEXT);
}

GAME_TEST(MM8Events, NativeClassSetAndAddRemainAssignmentsWithoutResettingLearnedStateOrVitals) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        const Character original = hero;
        ScopeGuard restore([&] { hero = original; });
        EvtInterpreter interpreter;
        selectClassEventTarget(&interpreter, CHOOSE_PLAYER1);
        for (EvtOpcode opcode : {EVENT_Set, EVENT_Add}) {
            for (int source = 0; source < mm8::kClassCount; ++source) {
                for (int destination = 0; destination < mm8::kClassCount; ++destination) {
                    SCOPED_TRACE(fmt::format("opcode={} source={} destination={}", std::to_underlying(opcode), source, destination));
                    hero = original;
                    hero.classType = *mm8::engineClass(source);
                    hero.health = 17;
                    hero.mana = 7;
                    hero.uBirthYear = 1101;
                    hero.uSkillPoints = 29;
                    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(13, MASTERY_GRANDMASTER));
                    const Character before = hero;
                    EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(opcode, destination)).type, EVT_FLOW_NEXT);
                    EXPECT_EQ(hero.classType, *mm8::engineClass(destination));
                    EXPECT_FALSE(hero.mm8ClassForm);
                    EXPECT_EQ(hero.health, before.health);
                    EXPECT_EQ(hero.mana, before.mana);
                    EXPECT_EQ(hero.uBirthYear, before.uBirthYear);
                    EXPECT_EQ(hero.experience, before.experience);
                    EXPECT_EQ(hero.uSkillPoints, before.uSkillPoints);
                    EXPECT_EQ(hero._stats, before._stats);
                    EXPECT_EQ(hero.pActiveSkills, before.pActiveSkills);
                    EXPECT_EQ(hero.mm8ActiveSkills, before.mm8ActiveSkills);
                    EXPECT_EQ(hero.bHaveSpell, before.bHaveSpell);
                    EXPECT_EQ(hero.mm8KnownSpells, before.mm8KnownSpells);
                }
            }
        }
    });
}

GAME_TEST(MM8Events, ClassInstructionUsesTheFifthFixedActivePartyAndSingleRandomSelections) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        ScopeGuard restore([&] { pParty->pCharacters = original; pParty->setActiveCharacterIndex(active); });
        const std::array<size_t, 5> members = {0, 2, 5, 7, 49};
        const auto resetMembers = [&] {
            for (size_t roster : members) {
                pParty->pCharacters.rosterAt(roster).classType = CLASS_MM8_KNIGHT;
                pParty->pCharacters.rosterAt(roster).mm8ClassForm.reset();
            }
            pParty->pCharacters.setActiveRosterIds(members);
            pParty->setActiveCharacterIndex(3);
        };
        resetMembers();
        EvtInterpreter interpreter;
        selectClassEventTarget(&interpreter, CHOOSE_PLAYER5);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Set, 2)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->pCharacters.rosterAt(49).classType, CLASS_MM8_CLERIC);
        for (size_t slot = 0; slot < 4; ++slot)
            EXPECT_EQ(pParty->pCharacters[slot].classType, CLASS_MM8_KNIGHT);
        selectClassEventTarget(&interpreter, CHOOSE_ACTIVE);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Add, 5)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->pCharacters.rosterAt(7).classType, CLASS_MM8_CHAMPION);
        resetMembers();
        auto *random = application->component<EngineRandomComponent>();
        const auto before = random->captureGameplayState();
        const size_t chosen = grng->random(static_cast<int>(members.size()));
        const auto afterOneChoice = random->captureGameplayState();
        random->restoreGameplayState(before);
        selectClassEventTarget(&interpreter, CHOOSE_RANDOM);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Add, 3)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(random->captureGameplayState(), afterOneChoice);
        for (size_t slot = 0; slot < members.size(); ++slot)
            EXPECT_EQ(pParty->pCharacters[slot].classType, slot == chosen ? CLASS_MM8_PRIEST_OF_LIGHT : CLASS_MM8_KNIGHT);
        selectClassEventTarget(&interpreter, CHOOSE_PARTY);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Set, 0)).type, EVT_FLOW_NEXT);
        for (const auto &character : pParty->pCharacters)
            EXPECT_EQ(character.classType, CLASS_MM8_NECROMANCER);
        pParty->pCharacters.setActiveRosterIds({});
        pParty->setActiveCharacterIndex(-1);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Add, 4)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->pCharacters.rosterAt(49).classType, CLASS_MM8_NECROMANCER); // Empty party selection is still a no-op.
    });
}

GAME_TEST(MM8Events, UnboundRegisteredClassRefusesTheWholeInstructionAndNeverAliasesItsNativeShadow) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const auto global = engine->_globalEventMap;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->_globalEventMap = global;
        });
        const std::array<size_t, 5> members = {0, 2, 5, 7, 49};
        for (size_t roster : members)
            pParty->pCharacters.rosterAt(roster).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.setActiveRosterIds(members);
        pParty->setActiveCharacterIndex(0);
        auto &last = pParty->pCharacters.rosterAt(49);
        // Explicit identity-only negative fixture. An unbound native command must refuse any registered identity
        // before consulting its provider or using its wire shadow. No fixture refs survive into a drawn frame.
        last.mm8ClassForm = mm8::ClassFormRef{"test.evt:registered", 1};
        const auto ref = last.mm8ClassForm;
        const int health = last.health;
        const auto skills = last.pActiveSkills;
        EvtInterpreter interpreter;
        selectClassEventTarget(&interpreter, CHOOSE_PARTY);
        for (EvtOpcode opcode : {EVENT_Set, EVENT_Add}) {
            EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(opcode, 5)).type, EVT_FLOW_STOP);
            for (size_t roster : members)
                EXPECT_EQ(pParty->pCharacters.rosterAt(roster).classType, CLASS_MM8_KNIGHT);
            EXPECT_EQ(last.mm8ClassForm, ref);
            EXPECT_EQ(last.health, health);
            EXPECT_EQ(last.pActiveSkills, skills);
            EXPECT_EQ(engine->_statusBar->get(), "This class change is unavailable for this character.");
        }
        EXPECT_THROW(setEvtVariable(last, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION)), Exception);
        EXPECT_THROW(addEvtVariable(last, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION)), Exception);
        EXPECT_EQ(last.classType, CLASS_MM8_KNIGHT);
        EXPECT_EQ(last.mm8ClassForm, ref);
        EXPECT_FALSE(compareEvtVariable(last, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT)));
        selectClassEventTarget(&interpreter, CHOOSE_PLAYER5);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4)).type, EVT_FLOW_NEXT);
        last.mm8ClassForm.reset();
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4)).type, EVT_FLOW_JUMP);
        for (int invalid : std::array<int, 3>{std::to_underlying(CLASS_KNIGHT),
            std::to_underlying(CLASS_MM8_CHAMPION) + 256, std::to_underlying(CLASS_MM8_CHAMPION) - 256}) {
            EXPECT_THROW(setEvtVariable(last, VAR_Class, invalid), Exception);
            EXPECT_THROW(addEvtVariable(last, VAR_Class, invalid), Exception);
            EXPECT_EQ(last.classType, CLASS_MM8_KNIGHT);
        }
        // The ordinary topic check must use the same nonaliasing rule, even when a shadow would satisfy it.
        for (size_t roster : members)
            pParty->pCharacters.rosterAt(roster).mm8ClassForm = ref;
        auto *random = application->component<EngineRandomComponent>();
        const auto before = random->captureGameplayState();
        (void)grng->random(static_cast<int>(members.size()));
        const auto afterOneChoice = random->captureGameplayState();
        random->restoreGameplayState(before);
        selectClassEventTarget(&interpreter, CHOOSE_RANDOM);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Set, 5)).type, EVT_FLOW_STOP);
        EXPECT_EQ(random->captureGameplayState(), afterOneChoice);
        const std::string topic = dateEventRecord(1800, 0, EVENT_OnCanShowDialogItemCmp, {2, 0, 4, 0, 0, 0, 3}) +
            dateEventRecord(1800, 1, EVENT_SetCanShowDialogItem, {0}) + dateEventRecord(1800, 2, EVENT_EndCanShowDialogItem, {0}) +
            dateEventRecord(1800, 3, EVENT_SetCanShowDialogItem, {1}) + dateEventRecord(1800, 4, EVENT_EndCanShowDialogItem, {0});
        engine->_globalEventMap = EvtProgram::load(Blob::fromString(topic), GameTitle::MM8);
        EXPECT_FALSE(canShowTopic(1800));
        last.mm8ClassForm.reset();
        EXPECT_TRUE(canShowTopic(1800));
    });
}

GAME_TEST(MM8Events, ClassWritingFunctionsRefuseBeforeEffectsWhileInstructionGuardsRemainLocal) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const auto program = engine->_localEventMap;
        const int oldValue = engine->_persistentVariables.mapVars[0];
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->_localEventMap = program;
            engine->_persistentVariables.mapVars[0] = oldValue;
        });
        pParty->pCharacters[0].mm8ClassForm = mm8::ClassFormRef{"test.evt:registered", 1};
        engine->_persistentVariables.mapVars[0] = 0;
        // The regular processor refuses unsupported class-writing functions before even their earlier prefix.
        const std::string source = dateEventRecord(1800, 0, EVENT_Set, {0x7D, 0, 9, 0, 0, 0}) +
            dateEventRecord(1800, 1, EVENT_Set, {2, 0, 5, 0, 0, 0}) +
            dateEventRecord(1800, 2, EVENT_Set, {0x7D, 0, 10, 0, 0, 0}) + dateEventRecord(1800, 3, EVENT_Exit, {0});
        engine->_localEventMap = EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
        runEvent(EvtContext(EVT_SOURCE_MAP, 1800));
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        EXPECT_EQ(engine->_statusBar->get(), "This class-changing event is unavailable for the current party.");
        // The lower-level instruction contract stays local: callers executing individual commands do not gain
        // whole-function admission or rollback of an earlier command. A refused command returns STOP.
        EvtInterpreter interpreter;
        interpreter.prepare(EvtContext(EVT_SOURCE_MAP, 1800));
        EXPECT_EQ(interpreter.executeInstruction(engine->_localEventMap.instruction(1800, 0)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 9);
        EXPECT_EQ(interpreter.executeInstruction(engine->_localEventMap.instruction(1800, 1)).type, EVT_FLOW_STOP);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 9);
        EXPECT_EQ(pParty->pCharacters[0].mm8ClassForm, (mm8::ClassFormRef{"test.evt:registered", 1}));
        EXPECT_EQ(engine->_statusBar->get(), "This class change is unavailable for this character.");
    });
}

static EvtInstruction experienceEventInstruction(EvtOpcode opcode, int value) {
    EvtInstruction instruction(opcode);
    instruction.data.variable_descr.type = VAR_Experience;
    instruction.data.variable_descr.value = value;
    instruction.target_step = 17;
    return instruction;
}

static EvtTargetCharacter fixedEventSlot(size_t slot) {
    return slot == 4 ? CHOOSE_PLAYER5 : static_cast<EvtTargetCharacter>(slot);
}

GAME_TEST(MM8Events, EmptyFixedSlotsSkipByDefaultAndCompatibilityTargetsNativeStorageZero) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const bool originalFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(originalFix);
        });
        EXPECT_TRUE(originalFix);
        const std::array<size_t, 5> order = {4, 1, 49, 2, 0}; // Native0 is inactive in every underfilled party.
        auto *random = application->component<EngineRandomComponent>();
        for (bool fixed : {true, false}) {
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fixed);
            for (size_t count = 0; count <= order.size(); ++count) {
                for (size_t slot = 0; slot < order.size(); ++slot) {
                    SCOPED_TRACE(fmt::format("fixed={} occupied={} slot={}", fixed, count, slot));
                    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
                        auto &character = pParty->pCharacters.rosterAt(roster);
                        character.classType = CLASS_MM8_KNIGHT;
                        character.mm8ClassForm.reset();
                        character.experience = 1000 + roster;
                    }
                    pParty->pCharacters.setActiveRosterIds(std::span(order).first(count));
                    pParty->setActiveCharacterIndex(count ? 0 : -1);
                    std::optional<size_t> target;
                    if (slot < count) {
                        target = order[slot];
                    } else if (!fixed) {
                        target = 0;
                    }
                    const auto beforeRng = random->captureGameplayState();
                    EvtInterpreter interpreter;
                    selectClassEventTarget(&interpreter, fixedEventSlot(slot));
                    EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4)).type,
                        target ? EVT_FLOW_JUMP : EVT_FLOW_NEXT);
                    EXPECT_EQ(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 100)).type, EVT_FLOW_NEXT);
                    EXPECT_EQ(interpreter.executeInstruction(experienceEventInstruction(EVENT_Subtract, 25)).type, EVT_FLOW_NEXT);
                    EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Set, 5)).type, EVT_FLOW_NEXT);
                    EXPECT_EQ(random->captureGameplayState(), beforeRng);
                    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
                        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, 1000u + roster + (target == roster ? 75 : 0));
                        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).classType, target == roster ? CLASS_MM8_CHAMPION : CLASS_MM8_KNIGHT);
                    }
                    EXPECT_EQ(pParty->pCharacters.size(), count);
                    for (size_t occupied = 0; occupied < count; ++occupied)
                        EXPECT_EQ(pParty->pCharacters.rosterIdAt(occupied), order[occupied]);
                }
            }
        }
    });
}

GAME_TEST(MM8Events, FiveFixedRewardBlocksDoNotDuplicateExperienceOrMutateAnInactiveBodyWithTheFix) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const bool originalFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(originalFix);
        });
        const std::array<size_t, 5> order = {4, 1, 49, 2, 0};
        for (bool fixed : {true, false}) {
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fixed);
            for (size_t count = 1; count <= order.size(); ++count) {
                SCOPED_TRACE(fmt::format("fixed={} occupied={}", fixed, count));
                for (auto &character : pParty->pCharacters.roster())
                    character.experience = 1000;
                pParty->pCharacters.setActiveRosterIds(std::span(order).first(count));
                pParty->setActiveCharacterIndex(0);
                EvtInterpreter interpreter;
                for (size_t slot = 0; slot < order.size(); ++slot) {
                    selectClassEventTarget(&interpreter, fixedEventSlot(slot));
                    EXPECT_EQ(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 10)).type, EVT_FLOW_NEXT);
                }
                for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
                    const bool occupied = std::ranges::find(std::span(order).first(count), roster) != std::span(order).first(count).end();
                    const int legacyExtra = !fixed && roster == 0 ? static_cast<int>(order.size() - count) * 10 : 0;
                    EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, 1000u + (occupied ? 10 : 0) + legacyExtra);
                }
            }
        }
    });
}

GAME_TEST(MM8Events, EmptyFixedTargetPolicyPreservesInvalidSelectorAndEmptyRandomRefusals) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const bool originalFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(originalFix);
        });
        auto *random = application->component<EngineRandomComponent>();
        for (bool fixed : {true, false}) {
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fixed);
            pParty->pCharacters.setActiveRosterIds({});
            pParty->setActiveCharacterIndex(-1);
            const auto before = random->captureGameplayState();
            const auto experience = pParty->pCharacters.rosterAt(0).experience;
            EvtInterpreter interpreter;
            for (int invalid : {-1, 8, 255}) {
                selectClassEventTarget(&interpreter, static_cast<EvtTargetCharacter>(invalid));
                EXPECT_THROW(static_cast<void>(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 10))), Exception);
                EXPECT_THROW(static_cast<void>(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4))), Exception);
            }
            for (EvtTargetCharacter selection : {CHOOSE_ACTIVE, CHOOSE_RANDOM}) {
                selectClassEventTarget(&interpreter, selection);
                EXPECT_THROW(static_cast<void>(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 10))), Exception);
                EXPECT_THROW(static_cast<void>(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4))), Exception);
            }
            selectClassEventTarget(&interpreter, CHOOSE_PARTY);
            EXPECT_EQ(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 10)).type, EVT_FLOW_NEXT);
            EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Compare, 4)).type, EVT_FLOW_NEXT);
            EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, experience);
            EXPECT_EQ(random->captureGameplayState(), before);
        }
    });
}

static EvtInstruction partyVariableInstruction(EvtOpcode opcode, EvtVariable variable, int value) {
    EvtInstruction instruction(opcode);
    instruction.data.variable_descr.type = variable;
    instruction.data.variable_descr.value = value;
    instruction.target_step = 17;
    return instruction;
}

GAME_TEST(MM8Events, EmptyFixedSlotsStillExecutePartyOwnedQuestAndCurrencyOperationsExactlyOnce) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const bool originalFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
        const auto gold = pParty->uNumGold;
        const auto quests = pParty->_questBits;
        const int mapValue = engine->_persistentVariables.mapVars[0];
        const bool flash = bFlashQuestBook;
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(originalFix);
            pParty->uNumGold = gold;
            pParty->_questBits = quests;
            engine->_persistentVariables.mapVars[0] = mapValue;
            bFlashQuestBook = flash;
        });
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{4});
        pParty->setActiveCharacterIndex(0);
        const auto zeroExperience = pParty->pCharacters.rosterAt(0).experience;
        const auto activeExperience = pParty->pCharacters[0].experience;
        const auto zeroClass = pParty->pCharacters.rosterAt(0).classType;
        const auto activeClass = pParty->pCharacters[0].classType;
        const auto zeroAwards = pParty->pCharacters.rosterAt(0)._achievedAwardsBits;
        const auto activeAwards = pParty->pCharacters[0]._achievedAwardsBits;
        auto *random = application->component<EngineRandomComponent>();
        const auto rng = random->captureGameplayState();
        EvtInterpreter interpreter;
        selectClassEventTarget(&interpreter, CHOOSE_PLAYER5);
        constexpr int quest = 1;
        pParty->_questBits.reset(static_cast<QuestBit>(quest));
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Set, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
        EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(quest)]);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Compare, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_JUMP);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Subtract, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(quest)]);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Add, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
        EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(quest)]);
        pParty->uNumGold = 100;
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Add, VAR_FixedGold, 7)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->uNumGold, 107);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Subtract, VAR_FixedGold, 3)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->uNumGold, 104);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Set, VAR_FixedGold, 81)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->uNumGold, 81);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Compare, VAR_FixedGold, 81)).type, EVT_FLOW_JUMP);
        engine->_persistentVariables.mapVars[0] = 0;
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Add, VAR_MapPersistentVariable_0, 1)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
        EXPECT_EQ(interpreter.executeInstruction(experienceEventInstruction(EVENT_Add, 100)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(interpreter.executeInstruction(classEventInstruction(EVENT_Set, 5)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Add, VAR_Award, 1)).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, zeroExperience);
        EXPECT_EQ(pParty->pCharacters[0].experience, activeExperience);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).classType, zeroClass);
        EXPECT_EQ(pParty->pCharacters[0].classType, activeClass);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0)._achievedAwardsBits, zeroAwards);
        EXPECT_EQ(pParty->pCharacters[0]._achievedAwardsBits, activeAwards);
        EXPECT_EQ(pParty->pCharacters.size(), 1u);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 4u);
        EXPECT_EQ(random->captureGameplayState(), rng);
        const auto beforeRandom = random->captureGameplayState();
        (void)grng->random(1);
        const auto afterOneRandomChoice = random->captureGameplayState();
        random->restoreGameplayState(beforeRandom);
        selectClassEventTarget(&interpreter, CHOOSE_RANDOM);
        EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Compare, VAR_FixedGold, 81)).type, EVT_FLOW_JUMP);
        EXPECT_EQ(random->captureGameplayState(), afterOneRandomChoice);
    });
}

GAME_TEST(MM8Events, NativeZeroFallbackHasNoPortraitButRetainsQuestAutonoteAndSkillEventEffects) {
    game.goToMainMenu();
    createHero(game);
    game.goToGame();
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        const int active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        const bool originalFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
        const auto quests = pParty->_questBits;
        const auto notes = pParty->mm8AutonoteBits;
        const bool questFlash = bFlashQuestBook;
        const bool noteFlash = bFlashAutonotesBook;
        const auto notePage = autonoteBookDisplayType;
        ScopeGuard restore([&] {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(active);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(originalFix);
            pParty->_questBits = quests;
            pParty->mm8AutonoteBits = notes;
            bFlashQuestBook = questFlash;
            bFlashAutonotesBook = noteFlash;
            autonoteBookDisplayType = notePage;
        });
        ASSERT_FALSE(pAutonoteTxt[295].pText.empty());
        auto *random = application->component<EngineRandomComponent>();
        // Zero occupancy is a defensive dispatcher case, not an accepted empty-party campaign/save state.
        for (bool fixed : {true, false}) {
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fixed);
            for (size_t count : {size_t{0}, size_t{1}}) {
                SCOPED_TRACE(fmt::format("fixed={} occupied={}", fixed, count));
                pParty->pCharacters = original;
                const std::array<size_t, 1> members = {4};
                pParty->pCharacters.setActiveRosterIds(std::span(members).first(count));
                pParty->setActiveCharacterIndex(count ? 0 : -1);
                EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(0));
                const auto beforeZeroSkill = pParty->pCharacters.rosterAt(0).getSkillValue(SKILL_FIRE);
                const auto beforeOtherSkill = pParty->pCharacters.rosterAt(4).getSkillValue(SKILL_FIRE);
                const auto beforeRng = random->captureGameplayState();
                EvtInterpreter interpreter;
                selectClassEventTarget(&interpreter, CHOOSE_PLAYER5);
                constexpr int quest = 1;
                pParty->_questBits.reset(static_cast<QuestBit>(quest));
                EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Set, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
                EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(quest)]);
                EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Subtract, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
                EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(quest)]);
                EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Add, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_NEXT);
                EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(quest)]);
                EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Compare, VAR_QBits_QuestsDone, quest)).type, EVT_FLOW_JUMP);
                for (EvtOpcode opcode : {EVENT_Set, EVENT_Add}) {
                    pParty->setAutonote(295, false);
                    EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(opcode, VAR_AutoNotes, 295)).type, EVT_FLOW_NEXT);
                    EXPECT_TRUE(pParty->hasAutonote(295));
                    EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Compare, VAR_AutoNotes, 295)).type, EVT_FLOW_JUMP);
                    EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Subtract, VAR_AutoNotes, 295)).type, EVT_FLOW_NEXT);
                    EXPECT_FALSE(pParty->hasAutonote(295));
                }
                const CombinedSkillValue learned(3, MASTERY_EXPERT);
                EXPECT_EQ(interpreter.executeInstruction(partyVariableInstruction(EVENT_Set, VAR_FireSkill, learned.joined())).type, EVT_FLOW_NEXT);
                EXPECT_EQ(pParty->pCharacters.rosterAt(0).getSkillValue(SKILL_FIRE), fixed ? beforeZeroSkill : learned);
                EXPECT_EQ(pParty->pCharacters.rosterAt(4).getSkillValue(SKILL_FIRE), beforeOtherSkill);
                EXPECT_EQ(pParty->pCharacters.size(), count);
                if (count)
                    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 4u);
                EXPECT_EQ(random->captureGameplayState(), beforeRng);
            }
        }
    });
}
