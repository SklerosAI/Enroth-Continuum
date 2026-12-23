#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8NpcResources.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/ScopeGuard.h"

#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8NpcScriptTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

struct NpcScriptWrite {
    std::string file;
    int event = 0;
    EvtInstruction instruction;
};

static constexpr int guildGreeter = 58;
static constexpr int silentGreeting = 144;
static constexpr int guildGreetingFace = 2359;

static bool isNpcWrite(EvtOpcode opcode) {
    return opcode == EVENT_MoveNPC || opcode == EVENT_SetNPCGreeting || opcode == EVENT_SetNPCTopic ||
        opcode == EVENT_SetNPCGroupNews;
}

static std::vector<NpcScriptWrite> npcScriptWrites() {
    // Every NPC move, greeting, topic and group news write in the scripts as the game loads them.
    std::vector<NpcScriptWrite> result;
    for (const auto &[map, file] : npc_script_test::eventFiles()) {
        const EvtProgram program = npc_script_test::loadEvents(file);
        std::set<int> events;
        for (const EventTrigger &trigger : program.enumerateTriggersInSourceOrder(
                 {EVENT_MoveNPC, EVENT_SetNPCGreeting, EVENT_SetNPCTopic, EVENT_SetNPCGroupNews})) {
            if (!events.insert(trigger.eventId).second)
                continue;
            for (const EvtInstruction &instruction : program.function(trigger.eventId))
                if (isNpcWrite(instruction.opcode))
                    result.push_back({file, trigger.eventId, instruction});
        }
    }
    return result;
}

static bool isScriptRepair(const NpcScriptWrite &write) {
    // The NPC writes that the engine's MM8 quest repairs add to the shipped scripts.
    const EvtInstruction &ir = write.instruction;
    if (ir.opcode == EVENT_SetNPCTopic)
        return write.file == "d16.evt" && write.event == 10 && ir.data.npc_topic_descr.npc_id == 65 &&
            ir.data.npc_topic_descr.index == 0 && ir.data.npc_topic_descr.event_id == 116; // Sir Charles Quixote's Dragon Hunting.
    if (ir.opcode == EVENT_MoveNPC) // Cauri Blackthorne's moves.
        return ir.data.npc_move_descr.npc_id == 55 &&
            ((write.file == "global.evt" && write.event == 25 && ir.data.npc_move_descr.location_id == HOUSE_INVALID) ||
             (write.file == "out07.evt" && write.event == 132 && std::to_underlying(ir.data.npc_move_descr.location_id) == 304));
    return false;
}

static std::string writeName(const NpcScriptWrite &write) {
    return fmt::format("{}:{}:{}", write.file, write.event, write.instruction.step);
}

static void runNpcWrite(EngineController &game, const NpcScriptWrite &write) {
    game.runGameRoutine([&] {
        EvtInterpreter interpreter;
        interpreter.prepare(EvtContext(write.file == "global.evt" ? EVT_SOURCE_GLOBAL : EVT_SOURCE_MAP, write.event));
        const EvtFlow flow = interpreter.executeInstruction(write.instruction);
        EXPECT_EQ(flow.type, EVT_FLOW_NEXT);
    });
}

GAME_TEST(MM8NpcScriptDomains, EveryMoveGreetingTopicAndNewsWriteNamesSomethingTheGameHas) {
    // Every NPC move, greeting, topic and group news write in MM8's scripts names an NPC the game has, and a house with a
    // door, a greeting, a topic the game can run, or a group and a phrase it can say.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const std::vector<NpcScriptWrite> writes = npcScriptWrites();
    const auto doors = npc_script_test::houseDoors();
    std::map<EvtOpcode, int> shipped;
    std::vector<std::string> repairs;
    int intoHouses = 0, outOfHouses = 0;
    int clearedTopics = 0, scriptedTopics = 0, recruitTopics = 0;
    int clearedGreetings = 0, spokenGreetings = 0;
    std::vector<std::string> silentGreetings;
    for (const NpcScriptWrite &write : writes) {
        SCOPED_TRACE(writeName(write));
        const EvtInstruction &ir = write.instruction;
        if (isScriptRepair(write))
            repairs.push_back(writeName(write));
        else
            ++shipped[ir.opcode];
        if (ir.opcode == EVENT_SetNPCGroupNews) {
            ASSERT_GE(ir.data.npc_groups_descr.groups_id, 0);
            ASSERT_LT(ir.data.npc_groups_descr.groups_id, std::ssize(pNPCStats->pGroups));
            ASSERT_GT(ir.data.npc_groups_descr.group, 0);
            ASSERT_LT(ir.data.npc_groups_descr.group, std::ssize(pNPCStats->pCatchPhrases));
            EXPECT_FALSE(pNPCStats->pCatchPhrases[ir.data.npc_groups_descr.group].empty());
            continue;
        }
        const int npc = ir.opcode == EVENT_MoveNPC ? ir.data.npc_move_descr.npc_id :
            ir.opcode == EVENT_SetNPCTopic ? ir.data.npc_topic_descr.npc_id : ir.data.npc_descr.npc_id;
        ASSERT_GT(npc, 0);
        ASSERT_LT(npc, pNPCStats->uNumNewNPCs);
        EXPECT_FALSE(pNPCStats->pOriginalNPCData[npc].name.empty());
        if (ir.opcode == EVENT_MoveNPC) {
            const HouseId house = ir.data.npc_move_descr.location_id;
            if (house == HOUSE_INVALID) {
                ++outOfHouses;
            } else {
                ++intoHouses;
                EXPECT_TRUE(doors.contains(house)) << std::to_underlying(house);
            }
        } else if (ir.opcode == EVENT_SetNPCGreeting) {
            const int greeting = ir.data.npc_descr.greeting;
            ASSERT_GE(greeting, 0);
            ASSERT_LT(greeting, std::ssize(pNPCStats->pNPCGreetings));
            const NPCGreeting &lines = pNPCStats->pNPCGreetings[greeting];
            if (greeting == 0) {
                ++clearedGreetings;
            } else if (!lines.pGreeting1.empty() || !lines.pGreeting2.empty()) {
                ++spokenGreetings;
            } else {
                EXPECT_TRUE(lines.authored);
                silentGreetings.push_back(fmt::format("{}:{}", write.file, write.event));
            }
        } else {
            ASSERT_GE(ir.data.npc_topic_descr.index, 0);
            ASSERT_LT(ir.data.npc_topic_descr.index, 6);
            const int topic = ir.data.npc_topic_descr.event_id;
            ASSERT_GE(topic, 0);
            ASSERT_LT(topic, std::ssize(pNPCTopics));
            if (topic == 0) {
                ++clearedTopics;
                continue;
            }
            EXPECT_FALSE(pNPCTopics[topic].pTopic.empty()) << topic;
            if (engine->_globalEventMap.hasEvent(topic))
                ++scriptedTopics;
            else if (mm8::resolveNativeRecruitOffer(topic))
                ++recruitTopics;
            else
                ADD_FAILURE() << "Topic " << topic << " neither runs a global event nor offers a recruit";
        }
    }
    EXPECT_EQ(shipped[EVENT_SetNPCTopic], 212);
    EXPECT_EQ(shipped[EVENT_MoveNPC], 36);
    EXPECT_EQ(shipped[EVENT_SetNPCGroupNews], 27);
    EXPECT_EQ(shipped[EVENT_SetNPCGreeting], 23);
    std::ranges::sort(repairs);
    EXPECT_EQ(repairs, std::vector<std::string>({"d16.evt:10:6", "global.evt:25:45", "out07.evt:132:7"}));
    EXPECT_EQ(intoHouses, 20);
    EXPECT_EQ(outOfHouses, 18);
    EXPECT_EQ(clearedTopics, 53);
    EXPECT_EQ(scriptedTopics, 132);
    EXPECT_EQ(recruitTopics, 28);
    EXPECT_EQ(clearedGreetings, 1);
    EXPECT_EQ(spokenGreetings, 21);
    EXPECT_EQ(silentGreetings, std::vector<std::string>({"d19.evt:15"})); // A blank row, so the NPC greets with nothing.
}

GAME_TEST(MM8NpcScriptDomains, EveryMoveGreetingTopicAndNewsWriteLandsOnItsNpcOrGroup) {
    // Running each NPC move, greeting, topic and group news write puts its own operand into the record the game reads,
    // and a new greeting starts over from its first line.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    for (const NpcScriptWrite &write : npcScriptWrites()) {
        SCOPED_TRACE(writeName(write));
        const EvtInstruction &ir = write.instruction;
        if (ir.opcode == EVENT_SetNPCGreeting)
            pNPCStats->pNPCData[ir.data.npc_descr.npc_id].flags |= NPC_GREETED_SECOND; // A greeting heard twice before.
        ASSERT_NO_FATAL_FAILURE(runNpcWrite(game, write));
        if (ir.opcode == EVENT_MoveNPC) {
            EXPECT_EQ(pNPCStats->pNPCData[ir.data.npc_move_descr.npc_id].house, ir.data.npc_move_descr.location_id);
        } else if (ir.opcode == EVENT_SetNPCGreeting) {
            const NPCData &npc = pNPCStats->pNPCData[ir.data.npc_descr.npc_id];
            EXPECT_EQ(npc.greetingIndex, ir.data.npc_descr.greeting);
            EXPECT_FALSE(npc.flags & (NPC_GREETED_FIRST | NPC_GREETED_SECOND));
        } else if (ir.opcode == EVENT_SetNPCTopic) {
            const NPCData &npc = pNPCStats->pNPCData[ir.data.npc_topic_descr.npc_id];
            const std::array<unsigned int, 6> slots = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
            EXPECT_EQ(slots[ir.data.npc_topic_descr.index], static_cast<unsigned int>(ir.data.npc_topic_descr.event_id));
        } else {
            EXPECT_EQ(pNPCStats->pGroups[ir.data.npc_groups_descr.groups_id], ir.data.npc_groups_descr.group);
        }
        EXPECT_NO_THROW((void) captureMM8NewSessionNpcs(engine->_mm8SessionResources->view().npcs, *pNPCStats));
    }
}

GAME_TEST(MM8NpcScriptDomains, EveryScriptedMoveShowsTheNpcBehindTheNewDoorAndNotTheOldOne) {
    // An NPC that a script moves into a house is there when the party walks in through its door. One that a script
    // sends away is gone from the house the party found them in.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    engine->config->debug.NoActors.setValue(true); // Keeps lair guards from interrupting the walk-ups.
    engine->config->debug.NoDamage.setValue(true);
    const auto doors = npc_script_test::houseDoors();
    int arrivals = 0, departures = 0;
    for (const NpcScriptWrite &write : npcScriptWrites()) {
        if (write.instruction.opcode != EVENT_MoveNPC)
            continue;
        SCOPED_TRACE(writeName(write));
        const int npc = write.instruction.data.npc_move_descr.npc_id;
        const HouseId to = write.instruction.data.npc_move_descr.location_id;
        const HouseId from = pNPCStats->pNPCData[npc].house;
        if (to == HOUSE_INVALID && from != HOUSE_INVALID) {
            ASSERT_TRUE(doors.contains(from)) << std::to_underlying(from);
            ASSERT_NO_FATAL_FAILURE(npc_script_test::enterThroughItsDoor(game, from, doors.at(from)));
            EXPECT_CONTAINS(npc_script_test::houseResidents(), npc);
            game.goToGame();
        }
        ASSERT_NO_FATAL_FAILURE(runNpcWrite(game, write));
        const HouseId visit = to != HOUSE_INVALID ? to : from;
        if (visit == HOUSE_INVALID)
            continue; // Nobody saw them leave a house they were never in.
        ASSERT_TRUE(doors.contains(visit)) << std::to_underlying(visit);
        ASSERT_NO_FATAL_FAILURE(npc_script_test::enterThroughItsDoor(game, visit, doors.at(visit)));
        if (to != HOUSE_INVALID) {
            EXPECT_CONTAINS(npc_script_test::houseResidents(), npc);
            ++arrivals;
        } else {
            EXPECT_FALSE(npc_script_test::houseResidents().contains(npc));
            ++departures;
        }
        game.goToGame();
    }
    EXPECT_EQ(arrivals, 20);
    EXPECT_GT(departures, 0);
}

GAME_TEST(MM8NpcScriptDomains, DISABLED_SaveSilentGreeting) {
    // The guild dialogue assigned a silent greeting that made the next manual save fail.
    ASSERT_TRUE(engine->config->gameplay.FixMM8SilentNpcGreetingSaves.value());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(npc_script_test::arriveOn(game, "d19.blv"));

    const std::array roster = {pParty->pCharacters.rosterIdAt(0), size_t{34}};
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(roster);
        auto &member = pParty->pCharacters[1];
        member.conditions.resetAll();
        member.health = member.GetMaxHealth();
        member.conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime()); // An able Dyson makes the panel open the door.
        GameUI_ReloadPlayerPortraits(1, member.uCurrentFace);
    });
    const Vec3f stand(0, 3050, 513);
    ASSERT_TRUE(hasIndoorFloor(stand));
    ASSERT_EQ(pIndoor->faces.at(guildGreetingFace).eventId, 15);
    pParty->velocity = Vec3f();
    game.teleportTo(engine->_currentLoadedMapId, stand, 90, 28);
    game.pointMouseAtFace(guildGreetingFace);

    auto screens = tapes.screen();
    auto greeted = tapes.custom([] { return current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == guildGreeter; });
    auto silent = tapes.custom([] { return pNPCStats->pNPCData[guildGreeter].greetingIndex == silentGreeting; });
    test.startTaping();
    game.tick();
    ASSERT_EQ(engine->PickMouseForInteraction().pid, Pid::face(guildGreetingFace));
    game.pressAndReleaseButton(BUTTON_LEFT);
    for (int frame = 0; frame < 4 && !greeted.back(); ++frame)
        game.tick();
    EXPECT_EQ(greeted, tape(false, true));
    EXPECT_EQ(silent, tape(false, true));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_GAME);
    test.stopTaping();

    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    auto &fix = engine->config->gameplay.FixMM8SilentNpcGreetingSaves;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        auto provider = fixed ? nullptr : engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_FROM_OPTION);
        if (provider)
            engine->_mm8SessionResources.swap(provider);
        ScopeGuard restoreProvider([&] {
            if (provider)
                engine->_mm8SessionResources.swap(provider);
        });

        auto saveScreens = tapes.screen();
        auto status = tapes.statusBar();
        auto hasSave = tapes.custom([] { return ufs->exists("saves/save000.mm8"); });
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        game.pressGuiButton("GameMenu_SaveGame");
        game.tick(3);
        ASSERT_EQ(saveScreens.back(), SCREEN_SAVEGAME);
        game.pressGuiButton("SaveMenu_Save");
        game.tick(3);
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(8);
        test.stopTaping();

        EXPECT_EQ(hasSave, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(saveScreens.back(), fixed ? SCREEN_GAME : SCREEN_SAVEGAME);
        if (!fixed) {
            EXPECT_CONTAINS(status, "MM8 save could not be confirmed.");
            game.goToGame();
        }
    }
}

GAME_TEST(MM8NpcScriptDomains, DISABLED_ReloadSilentGreeting) {
    // Loading the ordinary save retains the guild's silent greeting.
    ASSERT_TRUE(engine->config->gameplay.FixMM8SilentNpcGreetingSaves.value());
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    auto screens = tapes.screen();
    auto greeting = tapes.custom([] { return pNPCStats->pNPCData[guildGreeter].greetingIndex; });
    auto maps = tapes.custom([] { return engine->_currentLoadedMapId; });
    test.startTaping();
    game.tick();
    EXPECT_EQ(screens, tape(SCREEN_GAME));
    EXPECT_EQ(greeting, tape(silentGreeting));
    EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("d19.blv")));
}
