#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

#include "MM6CampaignChain.h"
#include "MM6SideQuests.h"

static constexpr int sorpigalWellFace = 921;
static constexpr Vec3f sorpigalWellFront(-13820, -5832, 161); // East of the New Sorpigal well, facing it from yaw 180.
static constexpr Vec3f sorpigalMightFaceFront(-8636, -5400, 0); // West of a face that sets a might bonus, facing it from yaw 0.
static constexpr int sorpigalWellWater = std::to_underlying(VAR_MapPersistentVariable_0) + 52; // Eight drinks, refilled every month.

static int wellWater() {
    int water = 0;
    while (MM6MapByteState(pOutdoor->mm6DeltaBytes).compare(sorpigalWellWater, water + 1))
        water++;
    return water;
}

namespace {

class FirstEventDraw final : public RandomEngine {
 public:
    float randomFloat() override { return 0.0f; }
    int random(int) override { return 0; }
    int peek(int) const override { return 0; }
    void seed(int) override {}
};

struct ScopedPartyAndNpcs {
    Party party = *pParty;
    NPCStats npcs = *pNPCStats;

    ~ScopedPartyAndNpcs() {
        *pParty = party;
        *pNPCStats = npcs;
    }
};

std::string variableWrite(char step, char opcode, unsigned char variable, char value) {
    return std::string("\x09\x01\x00", 3) + step + opcode + static_cast<char>(variable) + value + std::string(3, '\0');
}

std::string variableCompare(char step, unsigned char variable, char value, char target) {
    return std::string("\x0a\x01\x00", 3) + step + '\x0e' + static_cast<char>(variable) + value + std::string(3, '\0') +
           target;
}

std::string forPartyMember(char step, char who) {
    return std::string("\x05\x01\x00", 3) + step + '\x23' + who;
}

EvtProgram syntheticRewardEvent() {
    // Add 10 to fire resistance, Set magic resistance bonus to 20, Add 20 skill points, hire NPC 13 and check that
    // it's hired, then make the second character dead. Shipped MM6 scripts use each of these operands.
    return EvtProgram::load(Blob::fromString(variableWrite(0, '\x10', 46, 10) +
                                             variableWrite(1, '\x12', 55, 20) +
                                             variableWrite(2, '\x10', 225, 20) +
                                             variableWrite(3, '\x12', 214, 13) +
                                             variableCompare(4, 214, 13, 7) +
                                             forPartyMember(5, 1) +
                                             variableWrite(6, '\x12', 101, 0)),
                            GameTitle::MM6);
}

void startMM6NewGame(EngineController &game) {
    // MM6 has no new-game save yet, so the override seeds the map deltas and chest state from the game archives.
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> chestOptIn;
    mm6::testing::setNewGameSaveOverride([] {
        pMapDeltas.clear();
        for (const std::string &name : pGames_LOD->ls())
            if (name.ends_with(".dlv") || name.ends_with(".ddm"))
                pMapDeltas.emplace(name, Blob::copy(pGames_LOD->read(name)));
        mm6::resetChestTitleState(&mm6::chestTitleState());
        if (!mm6::restoreChestTitleState(GameTitle::MM6, &mm6::chestTitleState(), 0x12345678u, {}))
            throw std::runtime_error("MM6 chest title state did not restore");
    });
    game.runGameRoutine([&] { chestOptIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.runGameRoutine([] {
        for (Character &character : pParty->pCharacters) {
            for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
                const Skill skill = character.GetSkillIdxByOrder(order);
                if (skill != SKILL_INVALID && !character.pActiveSkills[skill])
                    character.pActiveSkills[skill] = CombinedSkillValue::novice();
            }
        }
        for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
            for (Character &character : pParty->pCharacters)
                for (Attribute stat : allStatAttributes())
                    character.IncreaseAttribute(stat);
    });
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    game.runGameRoutine([&] { chestOptIn.reset(); });
    mm6::testing::setNewGameSaveOverride({});
}

} // namespace

GAME_TEST(MM6EventVariables, InterpreterUsesMM6ResistanceSkillPointHireAndConditionStorage) {
    // MM6 scripts that touch resistances, skill points, hired NPCs or Dead used to throw before mutating anything.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ScopedPartyAndNpcs restore;
    EvtProgram program = syntheticRewardEvent();
    EvtInterpreter interpreter;

    for (Character &character : pParty->pCharacters) {
        character.sResFireBase = 5;
        character.sResMagicBonus = 0;
        character.uSkillPoints = 3;
        character.conditions.resetAll();
    }
    pNPCStats->pNPCData[13].flags &= ~NPC_HIRED;
    pParty->GetPlayingTime() = Time::fromHours(9); // A condition stamped at time zero reads as absent.

    for (int step = 0; step < 4; ++step)
        EXPECT_EQ(interpreter.executeInstruction(program.instruction(1, step)).type, EVT_FLOW_NEXT);
    for (const Character &character : pParty->pCharacters) {
        EXPECT_EQ(character.sResFireBase, 15);
        EXPECT_EQ(character.sResAirBase, 0);
        EXPECT_EQ(character.sResMagicBonus, 20);
        EXPECT_EQ(character.sResPhysicalBonus, 0);
        EXPECT_EQ(character.uSkillPoints, 23);
    }
    EXPECT_TRUE(pNPCStats->pNPCData[13].Hired());

    EvtFlow hired = interpreter.executeInstruction(program.instruction(1, 4));
    EXPECT_EQ(hired.type, EVT_FLOW_JUMP);
    EXPECT_EQ(hired.target, 7);

    EXPECT_EQ(interpreter.executeInstruction(program.instruction(1, 5)).type, EVT_FLOW_NEXT);
    EXPECT_EQ(interpreter.executeInstruction(program.instruction(1, 6)).type, EVT_FLOW_NEXT);
    EXPECT_FALSE(pParty->pCharacters[0].conditions.has(CONDITION_DEAD));
    EXPECT_TRUE(pParty->pCharacters[1].conditions.has(CONDITION_DEAD));
    EXPECT_FALSE(pParty->pCharacters[2].conditions.has(CONDITION_DEAD));
}

GAME_TEST(MM6EventVariables, FirstMapStatBonusAward) {
    // Clicking a first-map face that sets a stat bonus used to crash on the award animation, which MM6 has no icon for.
    auto mightTape = charTapes.stats(ATTRIBUTE_MIGHT);
    auto soundsTape = tapes.sounds();
    auto screenTape = tapes.screen();
    startMM6NewGame(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
    int faceId = -1;
    for (int i = 0; i < pOutdoor->faces.size(); i++)
        if (pOutdoor->faces[i].eventId == 150) // Sets the active character's might bonus to 10.
            faceId = i;
    ASSERT_NE(faceId, -1);
    game.teleportTo(engine->_currentLoadedMapId, pOutdoor->faces[faceId].boundingBox.center() - Vec3f(300, 0, 0), 0);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pointMouseAtFace(faceId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(mightTape.delta(), tape(0, 10, 0, 0));
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_quest);
    EXPECT_EQ(screenTape, tape(SCREEN_GAME));
}

GAME_TEST(MM6EventVariables, ShippedReputationWritesLandOncePerTargetedCharacter) {
    // MM6 reputation scripts used to throw. A write lands once per targeted character, so four times for the party.
    struct Write {
        int eventId;
        int whoStep;
        EvtTargetCharacter who;
        int writeStep;
        int reputation;
    };
    // Frank's reward in the New Sorpigal Town Hall adds 50 for the active character. Global event 30 subtracts 1000
    // from the whole party, of which only the low byte 232 counts. Global event 380 adds 200 for the whole party.
    for (Write write : {Write{326, 7, CHOOSE_ACTIVE, 9, 50}, Write{30, 8, CHOOSE_PARTY, 9, -928}, Write{380, 0, CHOOSE_PARTY, 6, 800}}) {
        ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
        ScopedPartyAndNpcs restore;
        const EvtInstruction &who = engine->_globalEventMap.instruction(write.eventId, write.whoStep);
        const EvtInstruction &reputation = engine->_globalEventMap.instruction(write.eventId, write.writeStep);
        ASSERT_EQ(who.opcode, EVENT_ForPartyMember);
        ASSERT_EQ(who.who, write.who);
        ASSERT_EQ(std::to_underlying(reputation.data.variable_descr.type), 215);
        pParty->mm6Reputation = 0;

        EvtInterpreter interpreter;
        EXPECT_EQ(interpreter.executeInstruction(who).type, EVT_FLOW_NEXT);
        EXPECT_EQ(interpreter.executeInstruction(reputation).type, EVT_FLOW_NEXT);
        EXPECT_EQ(pParty->mm6Reputation, write.reputation) << write.eventId;
    }
}

GAME_TEST(MM6EventMember, ClickWellWithNobodyActive) {
    // With nobody active, the New Sorpigal well's event refused to run. MM6 runs it, and each of its commands picked
    // its own member, so the luck check could read one member and the +2 Luck land on another who was already lucky.
    // It runs for one member who can act, picked once per click.
    for (bool nobodyActive : {false, true}) {
        game.goToMainMenu();
        startMM6NewGame(game);
        auto luckTape = charTapes.stats(ATTRIBUTE_LUCK);
        auto statusTape = tapes.statusBar();
        auto activeTape = tapes.activeCharacterIndex();
        auto waterTape = tapes.custom([] { return wellWater(); });
        game.teleportTo(engine->_currentLoadedMapId, sorpigalWellFront, 180);
        game.tick(10); // The event processor runs the well's monthly refill 30 game seconds after the map loads.
        game.pointMouseAtFace(sorpigalWellFace);
        test.startTaping();
        if (nobodyActive) {
            for (int character = 0; character < 4; character++) {
                game.pressAndReleaseKey(PlatformKey::KEY_A); // Each swings at the air and recovers.
                game.tick();
            }
        }
        for (int drink = 0; drink < 8; drink++) {
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        }
        test.stopTaping();
        if (nobodyActive) {
            EXPECT_EQ(activeTape, tape(1, 2, 3, -1));
            // One member drinks per click, and nobody drinks once his luck reaches 15. The second member starts at 16.
            EXPECT_EQ(luckTape, tape({11, 16, 13, 10}, {11, 16, 13, 12}, {11, 16, 15, 12}, {11, 16, 15, 14}, {13, 16, 15, 14}));
            EXPECT_EQ(statusTape, tape("Well", "+2 Luck permanent", "Refreshing!", "+2 Luck permanent", "Refreshing!", "+2 Luck permanent",
                                       "Refreshing!", "+2 Luck permanent"));
            EXPECT_EQ(waterTape, tape(8, 7, 6, 5, 4));
        } else {
            EXPECT_EQ(activeTape, tape(0));
            EXPECT_EQ(luckTape, tape({13, 16, 13, 10}, {15, 16, 13, 10}));
            EXPECT_EQ(statusTape, tape("+2 Luck permanent", "Refreshing!"));
            EXPECT_EQ(waterTape, tape(7, 6));
        }
    }
}

GAME_TEST(MM6EventMember, SpaceAtMightFaceWithNobodyActive) {
    // With nobody active, Space at a New Sorpigal face that sets a might bonus refused to run its event. MM6 runs it
    // for one member.
    startMM6NewGame(game);
    auto mightTape = charTapes.stats(ATTRIBUTE_MIGHT);
    auto statusTape = tapes.statusBar();
    auto activeTape = tapes.activeCharacterIndex();
    game.teleportTo(engine->_currentLoadedMapId, sorpigalMightFaceFront, 0);
    test.startTaping();
    for (int character = 0; character < 4; character++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A); // Each swings at the air and recovers.
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    EXPECT_EQ(activeTape, tape(1, 2, 3, -1));
    EXPECT_EQ(mightTape, tape({16, 9, 9, 9}, {16, 9, 9, 19}));
    EXPECT_EQ(statusTape, tape("Rest", "+10 Might temporary.")); // The mouse rests on the Rest button.
}

GAME_TEST(MM6EventMember, DiseaseTrapSkipsMembersWhoCannotAct) {
    // The dungeon trap could give severe disease to a paralyzed member while others could act.
    ASSERT_NO_FATAL_FAILURE(startMM6SideQuestGame(game));
    auto &fix = engine->config->gameplay.FixMM6RandomEventTargets;
    auto &noActors = engine->config->debug.NoActors;
    const bool oldFix = fix.value();
    const bool oldNoActors = noActors.value();
    MM_AT_SCOPE_EXIT(fix.setValue(oldFix); noActors.setValue(oldNoActors));
    noActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(enterMM6SideQuestDungeon(game, "outc2.odm", 151, "d14.blv"));
    pParty->pCharacters[0].conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());

    auto disease = charTapes.custom([](const Character &member) { return member.conditions.has(CONDITION_DISEASE_SEVERE); });
    auto paralyzed = charTapes.custom([](const Character &member) { return member.conditions.has(CONDITION_PARALYZED); });
    test.startTaping();
    game.tick();
    FirstEventDraw draw;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &draw;
    for (bool fixed : {true, false}) {
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(clickMM6CampaignChainIndoorEventFace(game, 21));
    }
    test.stopTaping();

    EXPECT_EQ(disease, tape({false, false, false, false}, {false, true, false, false}, {true, true, false, false}));
    EXPECT_EQ(paralyzed, tape({true, false, false, false}));
}
