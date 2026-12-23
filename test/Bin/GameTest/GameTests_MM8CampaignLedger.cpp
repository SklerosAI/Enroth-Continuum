#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/Evt/MM8EvtRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"
#include "GUI/GUIWindow.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Random/SequentialRandomEngine.h"
#include "Library/Snapshots/CommonSnapshots.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"

namespace campaign_ledger_test {

struct Script {
    std::string name;
    EvtProgram authored;
    bool repaired = false;
};

struct QuestBitRoute {
    int bit;
    bool journal;
    std::string_view setters;
    std::string_view clearers;
};

struct PromotionEvent {
    std::string_view at;
    int nativeClass;
    int steps;
};

using Location = std::pair<std::string, int>;

constexpr std::array questBitRoutes = {
    QuestBitRoute{3, true, "global:20", "global:28"},
    QuestBitRoute{5, true, "", ""},
    QuestBitRoute{7, true, "global:21", "global:12"},
    QuestBitRoute{9, true, "global:29", "global:32"},
    QuestBitRoute{11, true, "global:29", "global:41"},
    QuestBitRoute{13, true, "out03:197", "d09:171"},
    QuestBitRoute{14, true, "out03:197", "global:103 d19:201"},
    QuestBitRoute{15, true, "out03:197", "global:103 d19:201"},
    QuestBitRoute{16, true, "out03:197", "global:49 global:64"},
    QuestBitRoute{17, true, "out03:197", "global:49 global:64"},
    QuestBitRoute{18, true, "out03:197", "global:65"},
    QuestBitRoute{19, false, "d19:201", ""},
    QuestBitRoute{20, false, "global:103", ""},
    QuestBitRoute{21, false, "global:64", ""},
    QuestBitRoute{22, false, "global:49", ""},
    QuestBitRoute{23, false, "global:65", ""},
    QuestBitRoute{25, true, "global:42", "out03:197"},
    QuestBitRoute{26, true, "global:103", "global:103 d19:201"},
    QuestBitRoute{27, false, "d19:131", ""},
    QuestBitRoute{28, true, "global:95", "global:103 d19:201"},
    QuestBitRoute{30, true, "global:67", "global:65 d24:22"},
    QuestBitRoute{31, true, "global:64", "global:49 global:64"},
    QuestBitRoute{33, true, "global:49", "global:49 global:64"},
    QuestBitRoute{34, false, "d09:171", ""},
    QuestBitRoute{36, true, "global:107", "global:107"},
    QuestBitRoute{39, true, "global:22", "global:25 global:27 global:733"},
    QuestBitRoute{41, true, "global:153", "out02:75"},
    QuestBitRoute{42, true, "global:153", "out02:75"},
    QuestBitRoute{43, true, "global:153", "out02:75"},
    QuestBitRoute{44, true, "global:153", "out02:75"},
    QuestBitRoute{46, true, "out02:75", "global:164 global:165 global:166"},
    QuestBitRoute{48, true, "global:164 global:165 global:166", "global:170"},
    QuestBitRoute{50, true, "global:164 global:165 global:166", "global:169"},
    QuestBitRoute{52, true, "global:164 global:165 global:166", "global:168"},
    QuestBitRoute{54, true, "global:164 global:165 global:166", "global:167"},
    QuestBitRoute{56, false, "global:167 global:168 global:169 global:170", ""},
    QuestBitRoute{61, true, "global:46", "global:46"},
    QuestBitRoute{68, true, "global:35", "global:36"},
    QuestBitRoute{70, true, "global:52", "global:58"},
    QuestBitRoute{72, true, "global:54", "global:50"},
    QuestBitRoute{74, true, "global:60", "global:62"},
    QuestBitRoute{76, true, "global:69", "global:71"},
    QuestBitRoute{78, true, "global:78", "global:81"},
    QuestBitRoute{80, true, "global:83", "global:90"},
    QuestBitRoute{82, true, "global:86", "global:89"},
    QuestBitRoute{85, true, "", "global:20"}, // The new game party starts with it.
    QuestBitRoute{91, true, "global:110", "global:152"},
    QuestBitRoute{101, true, "global:175", "global:176"},
    QuestBitRoute{109, true, "global:177", "global:178"},
    QuestBitRoute{111, true, "global:182", "global:183"},
    QuestBitRoute{113, true, "global:179", "global:181"},
    QuestBitRoute{115, true, "global:201", "global:203"},
    QuestBitRoute{117, true, "global:188", "global:298"},
    QuestBitRoute{119, true, "global:187", "global:741"},
    QuestBitRoute{121, true, "global:210", "global:212"},
    QuestBitRoute{123, true, "global:232", "global:234"},
    QuestBitRoute{125, true, "global:238", "global:240"},
    QuestBitRoute{127, true, "global:193", "global:194"},
    QuestBitRoute{129, true, "global:198", "global:198"},
    QuestBitRoute{132, true, "", ""},
    QuestBitRoute{135, true, "global:19", "global:19 d05:10"},
    QuestBitRoute{137, true, "global:14", "global:14"},
    QuestBitRoute{139, true, "global:184", "global:186"},
    QuestBitRoute{142, true, "global:207", "global:208"},
    QuestBitRoute{150, true, "global:213", "global:214"},
    QuestBitRoute{152, true, "global:216", "global:217"},
    QuestBitRoute{154, true, "global:219", "global:219"},
    QuestBitRoute{157, true, "global:221", "global:221"},
    QuestBitRoute{160, true, "global:223", "global:225"},
    QuestBitRoute{162, true, "global:229", "global:231"},
    QuestBitRoute{164, true, "global:235", "global:237"},
    QuestBitRoute{166, true, "global:226", "global:228"},
    QuestBitRoute{172, true, "", ""},
    QuestBitRoute{173, true, "global:580 global:597", "global:597"},
    QuestBitRoute{176, true, "global:656", "global:656"},
    QuestBitRoute{177, true, "global:656", "global:656"},
    QuestBitRoute{178, true, "global:656", "global:656"},
    QuestBitRoute{228, false, "out02:3", ""},
    QuestBitRoute{229, false, "d19:6 d19:61 d19:62 d19:63 d19:64", "d19:1"},
    QuestBitRoute{230, false, "d22:6 d22:7 d22:451", "d22:5"},
    QuestBitRoute{231, false, "d07:6", "d07:1"},
    QuestBitRoute{232, false, "global:1 global:2 global:3 out01:500", ""},
    QuestBitRoute{233, false, "d17:8", "d17:5"},
    QuestBitRoute{234, false, "d16:10", "d16:5"},
    QuestBitRoute{236, true, "global:249", "global:249"},
    QuestBitRoute{284, true, "global:32", "global:29"},
};

constexpr std::array promotionEvents = {
    PromotionEvent{"global:25", 11, 5},
    PromotionEvent{"global:36", 7, 5},
    PromotionEvent{"global:58", 5, 5},
    PromotionEvent{"global:62", 15, 5},
    PromotionEvent{"global:71", 9, 5},
    PromotionEvent{"global:81", 3, 5},
    PromotionEvent{"global:89", 1, 5},
    PromotionEvent{"global:90", 13, 5},
    PromotionEvent{"global:733", 11, 4},
    PromotionEvent{"global:734", 7, 4},
    PromotionEvent{"global:735", 5, 4},
    PromotionEvent{"global:736", 15, 4},
    PromotionEvent{"global:737", 3, 4},
    PromotionEvent{"global:738", 1, 4},
    PromotionEvent{"global:739", 13, 4},
    PromotionEvent{"global:740", 9, 4},
};

std::vector<Script> scripts() {
    GameResourceArchive archive;
    archive.open(*dfs, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    std::vector<std::string> names = {"global"};
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (file.ends_with(".odm") || file.ends_with(".blv"))
            names.push_back(ascii::toLower(file.substr(0, file.size() - 4)));
    }
    std::vector<Script> result;
    for (const std::string &name : names) {
        if (!archive.exists(name + ".evt"))
            continue; // A map that ships no script of its own.
        const Blob authored = lod::decodeMaybeCompressed(archive.read(name + ".evt"));
        const Blob runtime = engine->resources()->eventsData(name + ".evt");
        result.push_back({name, EvtProgram::load(authored, GameTitle::MM8), authored.str() != runtime.str()});
    }
    return result;
}

template<class Callback>
void forEachInstruction(const EvtProgram &program, Callback &&callback) {
    for (int event = 0; event <= 0xFFFF; ++event)
        if (program.hasEvent(event))
            for (const EvtInstruction &ir : program.function(event))
                callback(event, ir);
}

std::string join(std::set<Location> locations) {
    std::vector<Location> sorted(locations.begin(), locations.end());
    std::ranges::sort(sorted, {}, [](const Location &at) { return std::tuple(at.first != "global", at.first, at.second); });
    std::string result;
    for (const auto &[file, event] : sorted)
        result += fmt::format("{}{}:{}", result.empty() ? "" : " ", file, event);
    return result;
}

bool isQuestBitStep(const EvtInstruction &ir, EvtOpcode opcode) {
    return ir.opcode == opcode && ir.data.variable_descr.type == VAR_QBits_QuestsDone;
}


void endInRavenshore(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool dragons, bool necromancers) {
    // Plays the ending from a new game with the fourth lord rescued and checks where the epilogue sends the council.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ASSERT_NE(engine->_currentLoadedMapId, ravenshore);
    pParty->_questBits.set(static_cast<QuestBit>(56)); // The fourth lord is rescued.
    pParty->_questBits.set(static_cast<QuestBit>(22), dragons);
    pParty->_questBits.set(static_cast<QuestBit>(19), necromancers);
    static constexpr std::array<int, 9> council = {24, 25, 64, 65, 66, 67, 68, 69, 76};
    auto houseTape = tapes.custom([] {
        std::array<HouseId, 9> result;
        for (size_t i = 0; i < council.size(); ++i)
            result[i] = pNPCStats->pNPCData[council[i]].house;
        return result;
    });
    auto topicTape = tapes.custom([] {
        const auto &npcs = pNPCStats->pNPCData;
        return std::array{npcs[23].dialogue_1_evt_id, npcs[23].dialogue_2_evt_id, npcs[53].dialogue_2_evt_id,
                          npcs[65].dialogue_1_evt_id, npcs[66].dialogue_1_evt_id, npcs[67].dialogue_1_evt_id,
                          npcs[68].dialogue_1_evt_id, npcs[69].dialogue_1_evt_id};
    });
    auto endedTape = tapes.questBit(static_cast<QuestBit>(228));
    auto experienceTape = tapes.totalExperience();
    auto screenTape = tapes.screen();
    auto mapTape = tapes.map();
    test.startTaping();
    game.tick(); // Record the council before the ending moves it.
    game.teleportTo(ravenshore, Vec3f(12894, -12153, 257), 270);
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    game.tick(51); // The certificate ignores input for its first five seconds.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW); // The farewell follows the rest of the ending's script.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.skipLoadingScreen(); // The party returns to Ravenshore's start.
    game.tick();
    test.stopTaping();

    std::array<HouseId, 9> expected = houseTape.front();
    auto move = [&](int npc, int house) {
        expected[std::ranges::find(council, npc) - council.begin()] = static_cast<HouseId>(house);
    };
    move(68, 183);
    move(24, 0);
    move(25, 0);
    if (dragons) {
        move(66, 178);
    } else {
        move(65, 179);
        move(64, 0);
    }
    if (necromancers) {
        move(69, 180);
        move(76, 0);
    } else {
        move(67, 182);
    }
    EXPECT_EQ(houseTape.back(), expected);
    auto expectedTopics = topicTape.front();
    expectedTopics[0] = 0;
    expectedTopics[1] = 157;
    expectedTopics[2] = 115;
    if (dragons)
        expectedTopics[4] = 129;
    else
        expectedTopics[3] = 122;
    if (necromancers)
        expectedTopics[7] = 150;
    else
        expectedTopics[5] = 136;
    expectedTopics[6] = 143;
    EXPECT_EQ(topicTape.back(), expectedTopics);
    EXPECT_EQ(endedTape, tape(false, true));
    EXPECT_EQ(experienceTape.delta(), 100000 * static_cast<int64_t>(pParty->pCharacters.size()));
    EXPECT_CONTAINS(screenTape, SCREEN_GAMEOVER_WINDOW);
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(mapTape.back(), ravenshore);
}

} // namespace campaign_ledger_test

GAME_TEST(MM8CampaignLedger, QuestBitRoutesMatchTheLedger) {
    // Every journal quest and branch bit is set and cleared only by the scripts the campaign ledger lists.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    const auto scripts = cl::scripts();
    ASSERT_EQ(scripts.size(), 62);
    std::map<int, std::set<cl::Location>> setters, clearers;
    for (const auto &script : scripts) {
        cl::forEachInstruction(script.authored, [&](int event, const EvtInstruction &ir) {
            if (cl::isQuestBitStep(ir, EVENT_Add) || cl::isQuestBitStep(ir, EVENT_Set))
                setters[ir.data.variable_descr.value].emplace(script.name, event);
            if (cl::isQuestBitStep(ir, EVENT_Subtract))
                clearers[ir.data.variable_descr.value].emplace(script.name, event);
        });
    }
    std::set<int> journal, ledgerJournal;
    for (QuestBit bit : pQuestTable.indices())
        if (!pQuestTable[bit].empty())
            journal.insert(std::to_underlying(bit));
    for (const auto &route : cl::questBitRoutes) {
        SCOPED_TRACE(route.bit);
        if (route.journal)
            ledgerJournal.insert(route.bit);
        EXPECT_EQ(cl::join(setters[route.bit]), route.setters);
        EXPECT_EQ(cl::join(clearers[route.bit]), route.clearers);
    }
    EXPECT_EQ(journal, ledgerJournal);
}

GAME_TEST(MM8CampaignLedger, AllianceSettersCheckTheRivalAlliance) {
    // The dragon and hunter alliances refuse each other. The Necromancers' Guild refuses an ally of the Temple of the Sun
    // where it makes its own alliance, and the Temple refuses an ally of the Guild at Oskar's door, not in his topic.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    struct Guard {
        int alliance;
        int rival;
        bool checked;
    };
    constexpr std::array guards = {Guard{21, 22, true}, Guard{22, 21, true}, Guard{19, 20, true}, Guard{20, 19, false}};
    const auto scripts = cl::scripts();
    for (const Guard &guard : guards) {
        SCOPED_TRACE(guard.alliance);
        int setterEvents = 0;
        for (const auto &script : scripts) {
            std::set<int> setting, checking;
            cl::forEachInstruction(script.authored, [&](int event, const EvtInstruction &ir) {
                if (cl::isQuestBitStep(ir, EVENT_Add) && ir.data.variable_descr.value == guard.alliance)
                    setting.insert(event);
                if (cl::isQuestBitStep(ir, EVENT_Compare) && ir.data.variable_descr.value == guard.rival)
                    checking.insert(event);
            });
            for (int event : setting) {
                setterEvents++;
                EXPECT_EQ(checking.contains(event), guard.checked);
            }
        }
        EXPECT_EQ(setterEvents, 1);
    }
    const auto temple = std::ranges::find(scripts, std::string("d22"), &cl::Script::name);
    ASSERT_NE(temple, scripts.end());
    EXPECT_TRUE(std::ranges::any_of(temple->authored.function(201), [](const EvtInstruction &ir) {
        return cl::isQuestBitStep(ir, EVENT_Compare) && ir.data.variable_descr.value == 19;
    })); // Oskar's door, the only way to his topics.
}

GAME_TEST(MM8CampaignLedger, OnlyRavenshoresArrivalEndsTheCampaign) {
    // The campaign has one ending, Ravenshore's arrival script, and the movies the ledger lists.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    std::vector<std::string> endings, movies;
    const auto scripts = cl::scripts();
    for (const auto &script : scripts) {
        cl::forEachInstruction(script.authored, [&](int event, const EvtInstruction &ir) {
            HouseId house = HOUSE_INVALID;
            if (ir.opcode == EVENT_SpeakInHouse)
                house = ir.data.house_id;
            else if (ir.opcode == EVENT_MoveToMap)
                house = ir.data.move_map_descr.house_id;
            if (house == HOUSE_THRONEROOM_WIN_GOOD || house == HOUSE_THRONEROOM_WIN_EVIL)
                endings.push_back(fmt::format("{}:{}:{} {}", script.name, event, ir.step, std::to_underlying(house)));
            if (ir.opcode == EVENT_ShowMovie)
                movies.push_back(fmt::format("{}:{} {}", script.name, event, ascii::toLower(trimRemoveQuotes(ir.str))));
        });
    }
    std::ranges::sort(movies);
    EXPECT_EQ(endings, std::vector<std::string>({"out02:3:6 600"}));
    EXPECT_EQ(movies, std::vector<std::string>({"d06:451 subcut", "d19:131 skeltrans", "d19:201 nightshade",
                                                "d24:22 savemino", "global:49 dragonsrevenge", "global:64 dragonhunters",
                                                "out02:75 confluxkey", "out03:197 overrept"}));

    const EvtProgram runtime = EvtProgram::load(engine->resources()->eventsData("out02.evt"), GameTitle::MM8);
    const auto authored = std::ranges::find(scripts, std::string("out02"), &cl::Script::name);
    ASSERT_NE(authored, scripts.end());
    const auto &ending = authored->authored.function(3);
    ASSERT_EQ(runtime.function(3).size(), ending.size());
    for (size_t i = 0; i < ending.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(runtime.function(3)[i].toString(EVT_SOURCE_MAP), ending[i].toString(EVT_SOURCE_MAP));
    }
}

GAME_TEST(MM8CampaignLedger, ClassChangesHappenOnlyInPromotionTopics) {
    // Every class change in the shipped scripts is one of the ledger's sixteen promotion topics.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    std::map<std::string, std::pair<std::set<int>, int>> changes;
    for (const auto &script : cl::scripts()) {
        cl::forEachInstruction(script.authored, [&](int event, const EvtInstruction &ir) {
            if ((ir.opcode == EVENT_Set || ir.opcode == EVENT_Add) && ir.data.variable_descr.type == VAR_Class) {
                auto &[classes, steps] = changes[fmt::format("{}:{}", script.name, event)];
                classes.insert(mm8::nativeClass(static_cast<Class>(ir.data.variable_descr.value)).value_or(-1));
                steps++;
            }
        });
    }
    std::map<std::string, std::pair<std::set<int>, int>> ledger;
    for (const auto &promotion : cl::promotionEvents)
        ledger[std::string(promotion.at)] = {{promotion.nativeClass}, promotion.steps};
    EXPECT_EQ(changes, ledger);
}

GAME_TEST(MM8CampaignLedger, ShippedScriptStepsHaveHandledValues) {
    // Every shipped variable step passes the interpreter's value check, so none is skipped with an error at runtime.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    std::set<EvtOpcode> opcodes;
    std::vector<std::string> skipped, repaired;
    for (const auto &script : cl::scripts()) {
        if (script.repaired)
            repaired.push_back(script.name);
        cl::forEachInstruction(script.authored, [&](int event, const EvtInstruction &ir) {
            opcodes.insert(ir.opcode);
            if (ir.opcode != EVENT_Compare && ir.opcode != EVENT_OnCanShowDialogItemCmp && ir.opcode != EVENT_Set &&
                ir.opcode != EVENT_Add && ir.opcode != EVENT_Subtract)
                return;
            const auto &variable = ir.data.variable_descr;
            if (variable.type == VAR_MM8_Players)
                return; // Read through the roster before any value check.
            const bool handled = variable.type == VAR_Class ? mm8::nativeClass(static_cast<Class>(variable.value)).has_value()
                                                            : isEvtVariableValueValid(ir.opcode, variable.type, variable.value);
            if (!handled)
                skipped.push_back(fmt::format("{}:{}:{}", script.name, event, ir.step));
        });
    }
    std::ranges::sort(repaired);
    EXPECT_EQ(skipped, std::vector<std::string>({"out07:131:4", "out07:131:6"})); // Item 0, which no character can carry.
    EXPECT_EQ(repaired, std::vector<std::string>({"d05", "d07", "d16", "d17", "d19", "d22", "d27", "d29", "global", "out01",
                                                  "out02", "out03", "out04", "out06", "out07"}));
    EXPECT_EQ(opcodes, std::set<EvtOpcode>({
        EVENT_Exit, EVENT_SpeakInHouse, EVENT_PlaySound, EVENT_MouseOver, EVENT_MoveToMap, EVENT_OpenChest,
        EVENT_SetTexture, EVENT_ShowMovie, EVENT_SetSprite, EVENT_Compare, EVENT_ChangeDoorState, EVENT_Add,
        EVENT_Subtract, EVENT_Set, EVENT_SummonMonsters, EVENT_CastSpell, EVENT_SpeakNPC, EVENT_SetFacesBit,
        EVENT_ToggleActorGroupFlag, EVENT_RandomGoTo, EVENT_InputString, EVENT_StatusText, EVENT_ShowMessage,
        EVENT_OnTimer, EVENT_ToggleIndoorLight, EVENT_SummonItem, EVENT_ForPartyMember, EVENT_Jmp, EVENT_OnMapReload,
        EVENT_SetNPCTopic, EVENT_MoveNPC, EVENT_GiveItem, EVENT_ChangeEvent, EVENT_OnCanShowDialogItemCmp,
        EVENT_EndCanShowDialogItem, EVENT_SetCanShowDialogItem, EVENT_SetNPCGroupNews, EVENT_SetNPCGreeting,
        EVENT_IsActorKilled, EVENT_OnMapLeave, EVENT_CharacterAnimation, EVENT_StopAnimation, EVENT_CheckItemsCount,
        EVENT_RemoveItems, EVENT_SpecialJump, EVENT_IsTotalBountyHuntingAwardInRange, EVENT_IsNPCInParty}));
}

GAME_TEST(MM8CampaignLedger, UnusedHeapVariantsAndTrollHomeFallbackHaveNoShippedEntry) {
    // No shipped entry reaches the unused heap scripts or the alternate Troll Home check for item zero.
    namespace cl = campaign_ledger_test;
    createClassProfileHero(game);
    constexpr int alternateTrollHome = 131;
    constexpr std::array unusedGlobal = {281, 283, 598};
    const auto checkGlobalEntry = [&](int event) {
        EXPECT_EQ(std::ranges::find(unusedGlobal, event), unusedGlobal.end()) << event;
    };
    for (const NPCData &npc : pNPCStats->pNPCData) {
        for (unsigned int event : {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                                   npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id})
            checkGlobalEntry(event);
    }
    for (const auto &script : cl::scripts()) {
        SCOPED_TRACE(script.name);
        const auto check = [&](int event, const EvtInstruction &ir) {
            if (ir.opcode == EVENT_SetNPCTopic)
                checkGlobalEntry(ir.data.npc_topic_descr.event_id);
            if (ir.opcode == EVENT_ChangeEvent)
                checkGlobalEntry(ir.data.event_id);
            if (script.name == "out07" && event == alternateTrollHome)
                EXPECT_FALSE(ir.opcode == EVENT_OnMapReload || ir.opcode == EVENT_OnMapLeave ||
                             ir.opcode == EVENT_OnTimer || ir.opcode == EVENT_OnLongTimer || ir.opcode == EVENT_OnDateTimer);
        };
        cl::forEachInstruction(script.authored, check);
        const auto effective = EvtProgram::load(engine->resources()->eventsData(script.name + ".evt"), GameTitle::MM8);
        cl::forEachInstruction(effective, check);
    }

    std::set<DecorationId> nativeInteractive;
    const auto collectDecorations = [&](const auto &map, bool trollHomeRegion) {
        ASSERT_EQ(map.decorations.size(), map.decorationNames.size());
        for (size_t i = 0; i < map.decorations.size(); ++i) {
            const int event = map.decorations[i].uEventID;
            if (trollHomeRegion)
                EXPECT_NE(event, alternateTrollHome);
            if (event)
                continue;
            std::string name;
            reconstruct(map.decorationNames[i], &name);
            const DecorationId id = pDecorationTable->decorationId(name);
            if (mm8IsInteractiveDecoration(id))
                nativeInteractive.insert(id);
        }
    };
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        SCOPED_TRACE(file);
        if (file.ends_with(".blv")) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            decodeMM8IndoorBase(pGames_LOD->read(file), base.get());
            collectDecorations(*base, false);
        } else if (file.ends_with(".odm")) {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            decodeMM8OutdoorBase(pGames_LOD->read(file), base.get());
            const bool trollHomeRegion = file == "out07.odm";
            collectDecorations(*base, trollHomeRegion);
            if (trollHomeRegion)
                for (const auto &model : base->modelExtras)
                    for (const auto &face : model.faces)
                        EXPECT_NE(face.eventId, alternateTrollHome);
        }
    }
    std::set<int> initialGlobal;
    for (DecorationId decoration : nativeInteractive) {
        SequentialRandomEngine rng;
        for (int roll = 0; roll < 8; ++roll) {
            const int event = mm8DecorationGlobalEvent(decoration, rng);
            checkGlobalEntry(event);
            initialGlobal.insert(event);
        }
    }
    EXPECT_TRUE(initialGlobal.contains(282));
}

GAME_TEST(MM8CampaignLedger, EndingEpilogueA) {
    // Without the dragon or the necromancer alliance, the epilogue sends Quixote and Oskar home.
    campaign_ledger_test::endInRavenshore(game, test, tapes, false, false);
}

GAME_TEST(MM8CampaignLedger, EndingEpilogueB) {
    // Allied with the dragons, the epilogue sends Deftclaw home instead of Quixote.
    campaign_ledger_test::endInRavenshore(game, test, tapes, true, false);
}

GAME_TEST(MM8CampaignLedger, EndingEpilogueC) {
    // Allied with the necromancers, the epilogue sends Sandro home instead of Oskar.
    campaign_ledger_test::endInRavenshore(game, test, tapes, false, true);
}

GAME_TEST(MM8CampaignLedger, EndingEpilogueD) {
    // Allied with the dragons and the necromancers, the epilogue sends Deftclaw and Sandro home.
    campaign_ledger_test::endInRavenshore(game, test, tapes, true, true);
}
