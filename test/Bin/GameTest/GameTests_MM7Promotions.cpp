#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Resources/ResourceManager.h"

#include "MM7CampaignChain.h"
#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/mm7_data.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MapEnums.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/MM7/MM7SaveValidation.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/PartyEnums.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Data/HouseEnums.h"
#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/Exception.h"

namespace {

constexpr std::string_view checkpointSlot = "saves/save000.mm7";
constexpr std::string_view checkpointFileName = "save000.mm7";
constexpr std::array<uint64_t, 4> checkpointExperienceBaseline = {3000, 3100, 3200, 3300};
constexpr int checkpointGoldBaseline = 4000;

std::pair<Vec3f, int> approachFace(const BLVFace &face) {
    Vec3f position = face.boundingBox.center() + 150 * face.facePlane.normal;
    position.z = face.boundingBox.z1;
    int yaw = std::lround(std::atan2(-face.facePlane.normal.y, -face.facePlane.normal.x) * 180 / std::numbers::pi);
    return {position, yaw};
}

bool eventOpensHouse(int eventId, HouseId houseId) {
    return engine->_localEventMap.hasEvent(eventId) && std::ranges::any_of(engine->_localEventMap.function(eventId), [houseId](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == houseId;
    });
}

bool eventGrantsVase(const EvtProgram &program, int eventId) {
    if (!program.hasEvent(eventId))
        return false;
    return std::ranges::any_of(program.function(eventId), [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_VASE);
    });
}

void leaveHouse(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type != SCREEN_GAME; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

NPCData *findHouseNpc(HouseId houseId) {
    auto npc = std::ranges::find_if(pNPCStats->pNPCData, [houseId](const NPCData &candidate) {
        return candidate.house == houseId;
    });
    EXPECT_NE(npc, pNPCStats->pNPCData.end());
    return npc == pNPCStats->pNPCData.end() ? nullptr : &*npc;
}

NPCData *findHouseNpcEvent(HouseId houseId, auto predicate) {
    auto npc = std::ranges::find_if(pNPCStats->pNPCData, [houseId, predicate](const NPCData &candidate) {
        std::array eventIds = {candidate.dialogue_1_evt_id, candidate.dialogue_2_evt_id, candidate.dialogue_3_evt_id,
                               candidate.dialogue_4_evt_id, candidate.dialogue_5_evt_id, candidate.dialogue_6_evt_id};
        return candidate.house == houseId && std::ranges::any_of(eventIds, [predicate](unsigned int eventId) {
            return eventId != 0 && engine->_globalEventMap.hasEvent(eventId) &&
                   std::ranges::any_of(engine->_globalEventMap.function(eventId), predicate);
        });
    });
    EXPECT_NE(npc, pNPCStats->pNPCData.end());
    return npc == pNPCStats->pNPCData.end() ? nullptr : &*npc;
}

bool selectNpcEvent(EngineController &game, NPCData *npc, unsigned int eventId) {
    std::array eventIds = {npc->dialogue_1_evt_id, npc->dialogue_2_evt_id, npc->dialogue_3_evt_id,
                           npc->dialogue_4_evt_id, npc->dialogue_5_evt_id, npc->dialogue_6_evt_id};
    auto event = std::ranges::find(eventIds, eventId);
    if (event == eventIds.end())
        return false;
    DialogueId line = static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (event - eventIds.begin()));
    auto topics = prepareScriptedNPCDialogueTopics(npc);
    auto option = std::ranges::find(topics, line);
    if (option == topics.end())
        return false;
    const char *prefix = current_screen_type == SCREEN_NPC_DIALOGUE ? "NpcDialogue_Option" : "HouseNpcDialogue_Option";
    game.pressGuiButton(fmt::format("{}{}", prefix, option - topics.begin()));
    game.tick();
    return true;
}

unsigned int findNpcEvent(NPCData *npc, auto predicate) {
    std::array eventIds = {npc->dialogue_1_evt_id, npc->dialogue_2_evt_id, npc->dialogue_3_evt_id,
                           npc->dialogue_4_evt_id, npc->dialogue_5_evt_id, npc->dialogue_6_evt_id};
    auto event = std::ranges::find_if(eventIds, [predicate](unsigned int eventId) {
        return eventId != 0 && engine->_globalEventMap.hasEvent(eventId) &&
               std::ranges::any_of(engine->_globalEventMap.function(eventId), predicate);
    });
    EXPECT_NE(event, eventIds.end());
    return event == eventIds.end() ? 0 : *event;
}

void openLaskerHouse(EngineController &game, NPCData *lasker) {
    game.teleportTo(MAP_ERATHIAN_SEWERS, Vec3f(), 0);
    auto door = std::ranges::find_if(pIndoor->faces, [](const BLVFace &face) {
        return face.Clickable() && eventOpensHouse(face.eventId, HOUSE_ERATHIAN_SEWERS_MASTER_THIEF);
    });
    ASSERT_NE(door, pIndoor->faces.end());
    auto [position, yaw] = approachFace(*door);
    game.teleportTo(MAP_ERATHIAN_SEWERS, position, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_ERATHIAN_SEWERS_MASTER_THIEF);
    auto entry = std::ranges::find(houseNpcs, lasker, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openTarinHouse(EngineController &game, NPCData *tarin) {
    game.teleportTo(MAP_HARMONDALE, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_TEMPLE_HARMONDALE))
            doors.push_back(approachFace(face));
    }
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_HARMONDALE, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE)
            break;
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // A street NPC can intercept the door interaction.
            game.tick();
        }
    }
    ASSERT_TRUE(current_screen_type == SCREEN_HOUSE || current_screen_type == SCREEN_NPC_DIALOGUE);
    if (current_screen_type != SCREEN_HOUSE)
        return; // A single resident NPC opens its dialogue immediately.
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_TEMPLE_HARMONDALE);
    auto entry = std::ranges::find(houseNpcs, tarin, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openMazimHouse(EngineController &game, NPCData *mazim) {
    game.teleportTo(MAP_MOUNT_NIGHON, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_MOUNT_NIGHON_DUSKS_HOME))
            doors.push_back(approachFace(face));
    }
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_MOUNT_NIGHON, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE)
            break;
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_MOUNT_NIGHON_DUSKS_HOME);
    auto entry = std::ranges::find(houseNpcs, mazim, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openThrushHouse(EngineController &game, NPCData *thrush) {
    game.teleportTo(MAP_ERATHIA, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_ERATHIA_THRUSH_RESIDENCE))
            doors.push_back(approachFace(face));
    }
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_ERATHIA, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE)
            break;
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_ERATHIA_THRUSH_RESIDENCE);
    auto entry = std::ranges::find(houseNpcs, thrush, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openOrgHouse(EngineController &game, NPCData *org) {
    game.teleportTo(MAP_ERATHIA, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces)
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_ERATHIA_ORG_HOUSE))
            doors.push_back(approachFace(face));
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_ERATHIA, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse->houseId() == HOUSE_ERATHIA_ORG_HOUSE)
            break;
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_ERATHIA_ORG_HOUSE);
    auto entry = std::ranges::find(houseNpcs, org, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openQuixoteHouse(EngineController &game, NPCData *quixote) {
    game.teleportTo(MAP_ERATHIA, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces)
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_ERATHIA_QUIXOTE_RESIDENCE))
            doors.push_back(approachFace(face));
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_ERATHIA, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE &&
            window_SpeakInHouse->houseId() == HOUSE_ERATHIA_QUIXOTE_RESIDENCE)
            break;
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_ERATHIA_QUIXOTE_RESIDENCE);
    auto entry = std::ranges::find(houseNpcs, quixote, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void leaveEmeraldIsland(EngineController &game) {
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(16154, 8560, 128), 180);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_EMERALD_ISLAND_MARKHAMS_HEADQUARTERS);
    game.pressGuiButton("House_Npc1"); // Thomas the Judge.
    game.tick();
    for (ItemId item : std::array{ITEM_POTION_CURE_WOUNDS, ITEM_QUEST_SEASHELL, ITEM_LONGBOW,
                                  ITEM_QUEST_FLOOR_TILE_W_MOON_INSIGNIA, ITEM_QUEST_LUTE,
                                  ITEM_QUEST_WEALTHY_HAT}) {
        pParty->setHoldingItem(Item(item));
        game.pressGuiButton("HouseNpcDialogue_Option1");
        game.tick();
    }
    game.pressGuiButton("HouseNpcDialogue_Option1"); // Complete the contest after the last hand-in.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("House_Npc0"); // Lord Markham.
    game.tick();
    game.pressGuiButton("HouseNpcDialogue_Option0"); // Congratulations.
    game.tick();
    game.pressGuiButton("HouseNpcDialogue_Option0"); // Your ship.
    game.tick();
    leaveHouse(game);
    game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(11008, 34, 193), 90);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressGuiButton("HouseNpcDialogue_Option0"); // Cast off.
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_HARMONDALE);
}

void openMarkhamManor(EngineController &game, NPCData *markham) {
    game.teleportTo(MAP_LORD_MARKHAMS_MANOR, Vec3f(), 0);
    auto door = std::ranges::find_if(pIndoor->faces, [](const BLVFace &face) {
        return face.Clickable() && eventOpensHouse(face.eventId, HOUSE_LORD_MARKHAMS_MANOR_LORD_MARKHAMS_CHAMBER);
    });
    ASSERT_NE(door, pIndoor->faces.end());
    auto [position, yaw] = approachFace(*door);
    game.teleportTo(MAP_LORD_MARKHAMS_MANOR, position, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_LORD_MARKHAMS_MANOR_LORD_MARKHAMS_CHAMBER);
    auto entry = std::ranges::find(houseNpcs, markham, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openSowerHouse(EngineController &game, NPCData *sower) {
    game.teleportTo(MAP_TULAREAN_FOREST, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces)
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_TULAREAN_FOREST_SOWER_RESIDENCE))
            doors.push_back(approachFace(face));
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_TULAREAN_FOREST, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE &&
            window_SpeakInHouse->houseId() == HOUSE_TULAREAN_FOREST_SOWER_RESIDENCE)
            break;
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_TULAREAN_FOREST_SOWER_RESIDENCE);
    auto entry = std::ranges::find(houseNpcs, sower, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

void openSnickHouse(EngineController &game, NPCData *snick) {
    game.teleportTo(MAP_AVLEE, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> doors;
    for (const BLVFace &face : pOutdoor->faces)
        if (face.Clickable() && eventOpensHouse(face.eventId, HOUSE_AVLEE_SNICK_HOUSE))
            doors.push_back(approachFace(face));
    ASSERT_FALSE(doors.empty());
    for (auto [position, yaw] : doors) {
        game.teleportTo(MAP_AVLEE, position, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse->houseId() == HOUSE_AVLEE_SNICK_HOUSE)
            break;
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_AVLEE_SNICK_HOUSE);
    auto entry = std::ranges::find(houseNpcs, snick, &HouseNpcDesc::npc);
    ASSERT_NE(entry, houseNpcs.end());
    if (houseNpcs.size() > 1) {
        game.pressGuiButton(fmt::format("House_Npc{}", entry - houseNpcs.begin()));
        game.tick();
    }
}

bool openFaerieKingDialogue(EngineController &game, NPCData *faerieKing) {
    const int faerieKingId = faerieKing - pNPCStats->pNPCData.data();
    game.teleportTo(MAP_HALL_UNDER_THE_HILL, Vec3f(), 0);
    auto audience = std::ranges::find_if(pIndoor->faces, [faerieKingId](const BLVFace &face) {
        return face.eventId != 0 && engine->_localEventMap.hasEvent(face.eventId) &&
               std::ranges::any_of(engine->_localEventMap.function(face.eventId),
                                   [faerieKingId](const EvtInstruction &instruction) {
                                       return instruction.opcode == EVENT_SpeakNPC &&
                                              instruction.data.npc_descr.npc_id == faerieKingId;
                                   });
    });
    ASSERT_NE(audience, pIndoor->faces.end());
    ASSERT_TRUE(audience->Pressure_Plate());
    const int audienceEvent = audience->eventId;
    game.runGameRoutine([audienceEvent] { runEvent(EvtContext(EVT_SOURCE_MAP, audienceEvent)); });
    game.tick();
    return current_screen_type == SCREEN_NPC_DIALOGUE;
}

int countVariableInstruction(const std::vector<EvtInstruction> &function, EvtOpcode opcode, EvtVariable variable,
                             int value) {
    return std::ranges::count_if(function, [=](const EvtInstruction &instruction) {
        return instruction.opcode == opcode && instruction.data.variable_descr.type == variable &&
               instruction.data.variable_descr.value == value;
    });
}

bool hasNpcTopicInstruction(const std::vector<EvtInstruction> &function, int npcId, int index, int eventId) {
    return std::ranges::any_of(function, [=](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SetNPCTopic && instruction.data.npc_topic_descr.npc_id == npcId &&
               instruction.data.npc_topic_descr.index == index && instruction.data.npc_topic_descr.event_id == eventId;
    });
}

void assertDisposableHeadlessProfile() {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    const auto profileRoot = mm7::startupNativeProfileRoot();
    ASSERT_TRUE(profileRoot);
    ASSERT_EQ(*profileRoot, std::filesystem::canonical(std::filesystem::path(ufs->displayPath(""))));
    ASSERT_EQ(window->nativeHandle(), nullptr);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
}

} // namespace

GAME_TEST(MM7Promotions, HunterPromotionSourceContract) {
    game.startNewGame();
    const std::vector<EvtInstruction> &request = engine->_globalEventMap.function(79);
    const std::vector<EvtInstruction> &promotion = engine->_globalEventMap.function(83);

    EXPECT_EQ(countVariableInstruction(request, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_FAERIE_MOUND_ACTIVE)),
              1);
    EXPECT_TRUE(hasNpcTopicInstruction(request, 45, 0, 80));
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_FAERIE_MOUND_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_RANGER)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Set, VAR_Class, std::to_underlying(CLASS_HUNTER)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_HUNTER)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 30000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_HUNTER_HONORARY)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 15000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_FAERIE_MOUND_ACTIVE)),
              1);
    EXPECT_TRUE(hasNpcTopicInstruction(promotion, 45, 0, 81));
    EXPECT_TRUE(hasNpcTopicInstruction(promotion, 52, 0, 0));
}

GAME_TEST(MM7Promotions, WarriorMagePromotionSourceContract) {
    game.startNewGame();
    const std::vector<EvtInstruction> &request = engine->_globalEventMap.function(67);
    const std::vector<EvtInstruction> &promotion = engine->_globalEventMap.function(68);

    EXPECT_EQ(countVariableInstruction(request, EVENT_Add, VAR_PlayerItemInHands,
                                       std::to_underlying(ITEM_QUEST_WORN_BELT)),
              1);
    EXPECT_EQ(countVariableInstruction(request, EVENT_Add, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_RED_DWARF_MINES_LIFT_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(request, EVENT_Add, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_ORACLE_RECOVERS_WORN_BELT)),
              1);
    EXPECT_TRUE(hasNpcTopicInstruction(request, 41, 0, 68));
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_RED_DWARF_MINES_LIFT_SABOTAGED)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_ARCHER)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Set, VAR_Class, std::to_underlying(CLASS_WARRIOR_MAGE)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_WARRIOR_MAGE)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 30000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_WARRIOR_MAGE_HONORARY)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 15000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_RED_DWARF_MINES_LIFT_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_FixedGold, 7500), 1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_ReputationInCurrentLocation, 5), 1);
    EXPECT_TRUE(hasNpcTopicInstruction(promotion, 41, 0, 69));

    game.teleportTo(MAP_RED_DWARF_MINES, Vec3f(), 0);
    const std::vector<EvtInstruction> &sabotage = engine->_localEventMap.function(383);
    EXPECT_EQ(countVariableInstruction(sabotage, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_RED_DWARF_MINES_LIFT_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(sabotage, EVENT_Compare, VAR_PlayerItemInHands,
                                       std::to_underlying(ITEM_QUEST_WORN_BELT)),
              1);
    EXPECT_EQ(countVariableInstruction(sabotage, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_RED_DWARF_MINES_LIFT_SABOTAGED)),
              1);
    EXPECT_EQ(countVariableInstruction(sabotage, EVENT_Subtract, VAR_PlayerItemInHands,
                                       std::to_underlying(ITEM_QUEST_WORN_BELT)),
              1);
    EXPECT_EQ(countVariableInstruction(sabotage, EVENT_Subtract, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_ORACLE_RECOVERS_WORN_BELT)),
              1);
}

GAME_TEST(MM7Promotions, CavalierPromotionSourceContract) {
    game.startNewGame();
    const std::vector<EvtInstruction> &request = engine->_globalEventMap.function(73);
    const std::vector<EvtInstruction> &promotion = engine->_globalEventMap.function(74);

    EXPECT_EQ(countVariableInstruction(request, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE)),
              1);
    EXPECT_TRUE(hasNpcTopicInstruction(request, 43, 0, 74));
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_HAUNTED_HOUSE_CLEARED)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_KNIGHT)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Set, VAR_Class, std::to_underlying(CLASS_CAVALIER)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_CHEVALIER)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 30000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_CHEVALIER_HONORARY)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 15000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE)),
              1);
    EXPECT_EQ(std::ranges::count_if(promotion, [](const EvtInstruction &instruction) {
                  return (instruction.opcode == EVENT_Add || instruction.opcode == EVENT_Set ||
                          instruction.opcode == EVENT_Subtract) &&
                         (instruction.data.variable_descr.type == VAR_FixedGold ||
                          instruction.data.variable_descr.type == VAR_RandomGold);
              }),
              0);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_ReputationInCurrentLocation, 5), 1);
    EXPECT_TRUE(hasNpcTopicInstruction(promotion, 43, 0, 75));

    game.teleportTo(MAP_HAUNTED_MANSION, Vec3f(), 0);
    const std::vector<EvtInstruction> &mapLeave = engine->_localEventMap.function(2);
    EXPECT_EQ(std::ranges::count(mapLeave, EVENT_OnMapLeave, &EvtInstruction::opcode), 1);
    auto allActorsKilled = std::ranges::find(mapLeave, EVENT_IsActorKilled, &EvtInstruction::opcode);
    ASSERT_NE(allActorsKilled, mapLeave.end());
    EXPECT_EQ(allActorsKilled->data.actor_descr.policy, KILL_CHECK_ANY);
    EXPECT_EQ(allActorsKilled->data.actor_descr.param, 0);
    EXPECT_EQ(allActorsKilled->data.actor_descr.num, 0);
    EXPECT_EQ(countVariableInstruction(mapLeave, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_HAUNTED_HOUSE_CLEARED)),
              1);
}

GAME_TEST(MM7Promotions, CrusaderPromotionSourceContract) {
    game.startNewGame();
    const std::vector<EvtInstruction> &request = engine->_globalEventMap.function(51);
    const std::vector<EvtInstruction> &promotion = engine->_globalEventMap.function(52);

    EXPECT_EQ(countVariableInstruction(request, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(request, EVENT_Set, VAR_NPCs2, 17), 1);
    EXPECT_TRUE(hasNpcTopicInstruction(request, 17, 0, 52));
    EXPECT_TRUE(std::ranges::any_of(request, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_MoveNPC && instruction.data.npc_move_descr.npc_id == 17 &&
               instruction.data.npc_move_descr.location_id == HOUSE_INVALID;
    }));

    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_KILLED)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_PALADIN)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Set, VAR_Class, std::to_underlying(CLASS_CRUSADER)), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_CRUSADER)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 30000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Award,
                                       std::to_underlying(AWARD_PROMOTION_CRUSADER_HONORARY)),
              4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Add, VAR_Experience, 15000), 4);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_NPCs2, 17), 1);
    EXPECT_EQ(countVariableInstruction(promotion, EVENT_Subtract, VAR_ReputationInCurrentLocation, 5), 1);
    EXPECT_EQ(std::ranges::count_if(promotion, [](const EvtInstruction &instruction) {
                  return (instruction.opcode == EVENT_Add || instruction.opcode == EVENT_Set ||
                          instruction.opcode == EVENT_Subtract) &&
                         (instruction.data.variable_descr.type == VAR_FixedGold ||
                          instruction.data.variable_descr.type == VAR_RandomGold);
              }),
              0);
    EXPECT_TRUE(hasNpcTopicInstruction(promotion, 17, 0, 53));
    EXPECT_TRUE(std::ranges::any_of(promotion, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_MoveNPC && instruction.data.npc_move_descr.npc_id == 17 &&
               instruction.data.npc_move_descr.location_id == HOUSE_ERATHIA_QUIXOTE_RESIDENCE;
    }));

    game.teleportTo(MAP_WROMTHRAXS_CAVE, Vec3f(), 0);
    const std::vector<EvtInstruction> &objective = engine->_localEventMap.function(376);
    EXPECT_EQ(std::ranges::count(objective, EVENT_OnTimer, &EvtInstruction::opcode), 1);
    auto timer = std::ranges::find(objective, EVENT_OnTimer, &EvtInstruction::opcode);
    ASSERT_NE(timer, objective.end());
    EXPECT_EQ(timer->data.timer_descr.alt_halfmin_interval, 7);
    EXPECT_EQ(countVariableInstruction(objective, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_ACTIVE)),
              1);
    EXPECT_EQ(countVariableInstruction(objective, EVENT_Compare, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_KILLED)),
              1);
    auto killCheck = std::ranges::find(objective, EVENT_IsActorKilled, &EvtInstruction::opcode);
    ASSERT_NE(killCheck, objective.end());
    EXPECT_EQ(killCheck->data.actor_descr.policy, KILL_CHECK_GROUPID);
    EXPECT_EQ(killCheck->data.actor_descr.param, 5);
    EXPECT_EQ(killCheck->data.actor_descr.num, 1);
    EXPECT_EQ(countVariableInstruction(objective, EVENT_Set, VAR_QBits_QuestsDone,
                                       std::to_underlying(QBIT_WROMTHRAX_KILLED)),
              1);
    EXPECT_TRUE(std::ranges::any_of(objective, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SpeakNPC && instruction.data.npc_descr.npc_id == 17;
    }));
    const std::vector<EvtInstruction> &activation = engine->_localEventMap.function(1);
    EXPECT_TRUE(std::ranges::any_of(activation, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_ToggleActorGroupFlag && instruction.data.actor_flag_descr.id == 5 &&
               instruction.data.actor_flag_descr.attr == ACTOR_UNKNOW11 && !instruction.data.actor_flag_descr.is_set;
    }));
}

GAME_TEST(MM7Promotions, PaladinCrusaderAttackInputPromotionPacket) {
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    engine->config->debug.NoDamage.setValue(true);
    NPCData *quixote = &pNPCStats->pNPCData[17];
    ASSERT_EQ(quixote->house, HOUSE_ERATHIA_QUIXOTE_RESIDENCE);
    ASSERT_EQ(quixote->dialogue_1_evt_id, 51u);

    std::array initialClasses = {CLASS_PALADIN, CLASS_KNIGHT, CLASS_PALADIN, CLASS_SORCERER};
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; ++i) {
        Character &character = pParty->pCharacters[i];
        character.classType = initialClasses[i];
        experience[i] = character.experience;
        character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_CHAMPION_SWORD));
        character.setSkillValue(SKILL_SWORD, CombinedSkillValue(30, MASTERY_GRANDMASTER));
        character._stats[ATTRIBUTE_MIGHT] = 200;
        character._stats[ATTRIBUTE_ACCURACY] = 200;
        character.uLevel = 100;
    }
    const int gold = pParty->GetGold();

    openQuixoteHouse(game, quixote);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_TRUE(selectNpcEvent(game, quixote, 51));
    ASSERT_TRUE(pParty->_questBits[QBIT_WROMTHRAX_ACTIVE]);
    ASSERT_FALSE(pParty->_questBits[QBIT_WROMTHRAX_KILLED]);
    ASSERT_TRUE(quixote->Hired());
    ASSERT_EQ(quixote->house, HOUSE_INVALID);
    ASSERT_EQ(quixote->dialogue_1_evt_id, 52u);
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    game.pressGuiButton("Game_Hireling1");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_TRUE(selectNpcEvent(game, quixote, 52)); // The hired promoter refuses before Wromthrax is dead.
    EXPECT_TRUE(pParty->_questBits[QBIT_WROMTHRAX_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_WROMTHRAX_KILLED]);
    EXPECT_TRUE(quixote->Hired());
    EXPECT_EQ(pParty->GetGold(), gold);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER_HONORARY]);
    }
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    game.teleportTo(MAP_WROMTHRAXS_CAVE, Vec3f(), 0);
    ASSERT_EQ(pActors.size(), 1u);
    Actor &wromthrax = pActors[0];
    ASSERT_EQ(wromthrax.monsterInfo.id, MONSTER_DRAGON_B);
    ASSERT_EQ(wromthrax.group, 5);
    ASSERT_TRUE(wromthrax.CanBeDamaged());
    const int initialHp = wromthrax.hp;
    game.teleportTo(MAP_WROMTHRAXS_CAVE, wromthrax.pos + Vec3f(0, -250, 0), 90);
    for (int attack = 0; attack < 400 && !wromthrax.IsNotAlive(); ++attack) {
        if (attack && attack % 10 == 0)
            game.teleportTo(MAP_WROMTHRAXS_CAVE, wromthrax.pos + Vec3f(0, -250, 0), 90);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(5);
    }
    EXPECT_LT(wromthrax.hp, initialHp);
    ASSERT_TRUE(wromthrax.IsNotAlive()) << "remaining HP: " << wromthrax.hp;
    for (int frame = 0; frame < 120 && wromthrax.aiState != Dead; ++frame)
        game.tick();
    ASSERT_EQ(wromthrax.aiState, Dead);

    const int caveReputation = pParty->GetPartyReputation();
    pParty->GetPlayingTime() += Duration::fromSeconds(211); // Event 376's authored seven-half-minute timer.
    game.tick();
    ASSERT_TRUE(pParty->_questBits[QBIT_WROMTHRAX_KILLED]);
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    std::array<uint64_t, 4> prePromotionExperience;
    for (int i = 0; i < 4; ++i) {
        prePromotionExperience[i] = pParty->pCharacters[i].experience;
        EXPECT_GT(prePromotionExperience[i], experience[i]); // Wromthrax's combat XP precedes the promotion reward.
    }
    ASSERT_TRUE(selectNpcEvent(game, quixote, 52));
    EXPECT_FALSE(pParty->_questBits[QBIT_WROMTHRAX_ACTIVE]);
    EXPECT_TRUE(pParty->_questBits[QBIT_WROMTHRAX_KILLED]);
    EXPECT_TRUE(quixote->Hired()); // Quest-NPC dismissal is deliberately deferred until this dialogue closes.
    EXPECT_EQ(quixote->house, HOUSE_ERATHIA_QUIXOTE_RESIDENCE);
    EXPECT_EQ(quixote->dialogue_1_evt_id, 53u);
    EXPECT_EQ(pParty->GetGold(), gold); // The authored Crusader promotion has no gold reward.
    EXPECT_EQ(pParty->GetPartyReputation(), caveReputation - 5);
    for (int i : {0, 2}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, CLASS_CRUSADER);
        EXPECT_EQ(pParty->pCharacters[i].experience, prePromotionExperience[i] + 30000);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER_HONORARY]);
    }
    for (int i : {1, 3}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, prePromotionExperience[i] + 15000);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER]);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CRUSADER_HONORARY]);
    }

    std::array<uint64_t, 4> promotedExperience;
    for (int i = 0; i < 4; ++i)
        promotedExperience[i] = pParty->pCharacters[i].experience;
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_FALSE(quixote->Hired());
    openQuixoteHouse(game, quixote);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    EXPECT_FALSE(selectNpcEvent(game, quixote, 52));
    EXPECT_EQ(pParty->GetGold(), gold);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].experience, promotedExperience[i]);
}

GAME_TEST(MM7Promotions, DragoonCreationMasteryAndCavalierQuest) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM7_DRAGOON_CLASS=1";
    game.startNewGame();
    auto &dragoon = pParty->pCharacters[0];
    dragoon.ChangeClass(CLASS_DRAGOON);
    EXPECT_TRUE(dragoon.pActiveSkills[SKILL_SPEAR]);
    EXPECT_TRUE(dragoon.pActiveSkills[SKILL_AIR]);
    EXPECT_EQ(skillMaxMasteryPerClass[CLASS_DRAGOON][SKILL_SPEAR], MASTERY_EXPERT);
    EXPECT_EQ(skillMaxMasteryPerClass[CLASS_LANCER][SKILL_SPEAR], MASTERY_MASTER);
    EXPECT_EQ(skillMaxMasteryPerClass[CLASS_DRAGOON][SKILL_BLASTER], skillMaxMasteryPerClass[CLASS_KNIGHT][SKILL_BLASTER]);
    EXPECT_FALSE(dragoon.pActiveSkills[SKILL_BLASTER]);
    for (Class finalClass : {CLASS_DRAGON_KNIGHT, CLASS_DREAD_LANCER}) {
        for (Skill skill : {SKILL_SPEAR, SKILL_PLATE, SKILL_ARMSMASTER, SKILL_AIR})
            EXPECT_EQ(skillMaxMasteryPerClass[finalClass][skill], MASTERY_GRANDMASTER);
        EXPECT_EQ(skillMaxMasteryPerClass[finalClass][SKILL_WATER], MASTERY_GRANDMASTER);
        EXPECT_EQ(skillMaxMasteryPerClass[finalClass][SKILL_STAFF], MASTERY_NOVICE);
        EXPECT_EQ(skillMaxMasteryPerClass[finalClass][SKILL_MACE], MASTERY_NOVICE);
        EXPECT_EQ(skillMaxMasteryPerClass[finalClass][SKILL_DODGE], MASTERY_NONE);
        EXPECT_EQ(skillMaxMasteryPerClass[finalClass][SKILL_STEALING], MASTERY_NONE);
    }
    EXPECT_TRUE(compareEvtVariable(dragoon, VAR_Class, std::to_underlying(CLASS_DRAGOON)));
    EXPECT_FALSE(compareEvtVariable(dragoon, VAR_Class, std::to_underlying(CLASS_KNIGHT)));
    EXPECT_TRUE(compareEvtVariable(dragoon, VAR_Class, std::to_underlying(CLASS_KNIGHT), true));
    pParty->pCharacters[1].classType = CLASS_ARCHER;
    pParty->pCharacters[2].classType = CLASS_CLERIC;
    pParty->pCharacters[3].classType = CLASS_SORCERER;
    NPCData *org = &pNPCStats->pNPCData[43];
    openOrgHouse(game, org);
    ASSERT_TRUE(selectNpcEvent(game, org, 73));
    ASSERT_TRUE(pParty->_questBits[QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE]);
    ASSERT_TRUE(selectNpcEvent(game, org, 74));
    EXPECT_EQ(dragoon.classType, CLASS_DRAGOON);
    pParty->_questBits.set(QBIT_HAUNTED_HOUSE_CLEARED);
    ASSERT_TRUE(selectNpcEvent(game, org, 74));
    EXPECT_EQ(dragoon.classType, CLASS_LANCER);
    EXPECT_EQ(pParty->pCharacters[1].classType, CLASS_ARCHER);
    leaveHouse(game);
    Blob saved = game.saveGame();
    dragoon.classType = CLASS_KNIGHT;
    game.loadGame(saved);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_LANCER);
    // Compatibility refusal must leave the primary and current party intact;
    // structural validation must still admit those bytes for atomic writes.
    ufs->write("saves/dragoon-test.mm7", saved);
    pParty->pCharacters[0].classType = CLASS_KNIGHT;
    const std::string incumbentSlot = engine->_lastLoadedSaveFileName;
    const bool incumbentTurnMode = pParty->bTurnBasedModeOn;
    ::setenv("ENROTH_MM7_DRAGOON_CLASS", "0", 1);
    bool admitted = true;
    game.runGameRoutine([&] { admitted = loadGame("dragoon-test.mm7"); });
    ::setenv("ENROTH_MM7_DRAGOON_CLASS", "1", 1);
    EXPECT_FALSE(admitted);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, incumbentSlot);
    EXPECT_EQ(pParty->bTurnBasedModeOn, incumbentTurnMode);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_KNIGHT);
    EXPECT_EQ(ufs->read("saves/dragoon-test.mm7").str(), saved.str());
    ufs->write("saves/!!!dragoon.mm7", saved);
    game.goToMainMenu();
    ::setenv("ENROTH_MM7_DRAGOON_CLASS", "0", 1);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.tick(10);
    ::setenv("ENROTH_MM7_DRAGOON_CLASS", "1", 1);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, incumbentSlot);
}

GAME_TEST(MM7Promotions, DragoonCreationOffersNineTrainableChoicesAndStartingMana) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM7_DRAGOON_CLASS=1";
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Class36");
    game.tick(2);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_DRAGOON);
    for (Class classType : {CLASS_DRAGOON, CLASS_LANCER, CLASS_DRAGON_KNIGHT, CLASS_DREAD_LANCER})
        EXPECT_FALSE(localization->classDescription(classType).empty());
    constexpr std::array choices = {SKILL_BOW, SKILL_PLATE, SKILL_WATER, SKILL_REPAIR, SKILL_MEDITATION,
                                    SKILL_PERCEPTION, SKILL_TRAP_DISARM, SKILL_ARMSMASTER, SKILL_LEARNING};
    for (int i = 0; i < 9; ++i) {
        const Skill skill = pParty->pCharacters[0].GetSkillIdxByOrder(i + 4);
        EXPECT_EQ(skill, choices[i]);
        ASSERT_NE(skill, SKILL_INVALID);
        EXPECT_NE(skillMaxMasteryPerClass[CLASS_DRAGOON][skill], MASTERY_NONE);
    }
    EXPECT_EQ(pParty->pCharacters[0].GetSkillIdxByOrder(13), SKILL_INVALID);
    game.pressGuiButton("PartyCreation_Skill8");
    game.pressGuiButton("PartyCreation_Skill8", BUTTON_RIGHT);
    game.tick(2);
    EXPECT_EQ(pParty->pCharacters[0].GetSkillIdxByOrder(3), SKILL_INVALID);
    game.moveMouse(0, 0);
    game.tick(2);
    for (int choice = 0; choice < 9 && pParty->pCharacters[0].GetSkillIdxByOrder(3) == SKILL_INVALID; ++choice) {
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", choice));
        game.tick(2);
    }
    ASSERT_NE(pParty->pCharacters[0].GetSkillIdxByOrder(3), SKILL_INVALID);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_DRAGOON);
    EXPECT_TRUE(pParty->pCharacters[0].pActiveSkills[SKILL_SPEAR]);
    EXPECT_TRUE(pParty->pCharacters[0].pActiveSkills[SKILL_AIR]);
    // Even the default low-Intelligence Goblin must be able to cast at start.
    EXPECT_EQ(pParty->pCharacters[0].GetMaxMana(), 5);
    EXPECT_EQ(pParty->pCharacters[0].mana, 5);
    pParty->pCharacters[0]._stats[ATTRIBUTE_INTELLIGENCE] = 13;
    EXPECT_EQ(pParty->pCharacters[0].GetMaxMana(), 7);
    Blob saved = game.saveGame();
    game.loadGame(saved);
    EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_DRAGOON);
}

GAME_TEST(MM7Promotions, KnightCavalierPhysicalPromotionPacket) {
    game.startNewGame();
    NPCData *org = &pNPCStats->pNPCData[43];
    ASSERT_EQ(org->house, HOUSE_ERATHIA_ORG_HOUSE);
    ASSERT_EQ(org->dialogue_1_evt_id, 73u);

    std::array initialClasses = {CLASS_KNIGHT, CLASS_ARCHER, CLASS_KNIGHT, CLASS_SORCERER};
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; ++i) {
        pParty->pCharacters[i].classType = initialClasses[i];
        experience[i] = pParty->pCharacters[i].experience;
    }
    const int gold = pParty->GetGold();

    openOrgHouse(game, org);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const int reputation = pParty->GetPartyReputation();
    ASSERT_TRUE(selectNpcEvent(game, org, 73));
    ASSERT_TRUE(pParty->_questBits[QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE]);
    ASSERT_FALSE(pParty->_questBits[QBIT_HAUNTED_HOUSE_CLEARED]);
    ASSERT_EQ(org->dialogue_1_evt_id, 74u);

    ASSERT_TRUE(selectNpcEvent(game, org, 74)); // The return topic refuses promotion before the mansion is cleared.
    EXPECT_TRUE(pParty->_questBits[QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_HAUNTED_HOUSE_CLEARED]);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPartyReputation(), reputation);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER_HONORARY]);
    }
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    game.teleportTo(MAP_HAUNTED_MANSION, Vec3f(), 0);
    ASSERT_FALSE(pActors.empty());
    ASSERT_FALSE(Actor::isActorKilled(KILL_CHECK_ANY, 0, 0));
    useCampaignChainTransition(game, MAP_HAUNTED_MANSION, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_BARROW_DOWNS);
    EXPECT_FALSE(pParty->_questBits[QBIT_HAUNTED_HOUSE_CLEARED]);

    game.teleportTo(MAP_HAUNTED_MANSION, Vec3f(), 0);
    for (Actor &actor : pActors)
        if (!actor.IsNotAlive())
            Actor::Die(actor.id); // Fixture the combat outcome; event 2 and the physical exit still own quest completion.
    ASSERT_TRUE(Actor::isActorKilled(KILL_CHECK_ANY, 0, 0));
    useCampaignChainTransition(game, MAP_HAUNTED_MANSION, 501);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_BARROW_DOWNS);
    ASSERT_TRUE(pParty->_questBits[QBIT_HAUNTED_HOUSE_CLEARED]);

    openOrgHouse(game, org);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_TRUE(selectNpcEvent(game, org, 74));
    EXPECT_FALSE(pParty->_questBits[QBIT_HAUNTED_HOUSE_UNDEAD_ACTIVE]);
    EXPECT_TRUE(pParty->_questBits[QBIT_HAUNTED_HOUSE_CLEARED]);
    EXPECT_EQ(org->dialogue_1_evt_id, 75u);
    EXPECT_EQ(pParty->GetGold(), gold); // The authored Cavalier promotion has no gold reward.
    EXPECT_EQ(pParty->GetPartyReputation(), reputation - 5);
    for (int i : {0, 2}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, CLASS_CAVALIER);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 30000);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER_HONORARY]);
    }
    for (int i : {1, 3}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 15000);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER]);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_CHEVALIER_HONORARY]);
    }

    std::array<uint64_t, 4> promotedExperience;
    for (int i = 0; i < 4; ++i)
        promotedExperience[i] = pParty->pCharacters[i].experience;
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    openOrgHouse(game, org);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    EXPECT_FALSE(selectNpcEvent(game, org, 74));
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPartyReputation(), reputation - 5);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].experience, promotedExperience[i]);
}

GAME_TEST(MM7Promotions, ArcherWarriorMagePhysicalPromotionPacket) {
    game.startNewGame();
    NPCData *snick = &pNPCStats->pNPCData[41];
    ASSERT_EQ(snick->house, HOUSE_AVLEE_SNICK_HOUSE);
    ASSERT_EQ(snick->dialogue_1_evt_id, 67u);

    std::array initialClasses = {CLASS_ARCHER, CLASS_KNIGHT, CLASS_ARCHER, CLASS_SORCERER};
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; ++i) {
        pParty->pCharacters[i].classType = initialClasses[i];
        experience[i] = pParty->pCharacters[i].experience;
    }
    const int gold = pParty->GetGold();

    openSnickHouse(game, snick);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const int reputation = pParty->GetPartyReputation();
    ASSERT_TRUE(selectNpcEvent(game, snick, 67));
    ASSERT_TRUE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_ACTIVE]);
    ASSERT_FALSE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_SABOTAGED]);
    ASSERT_TRUE(pParty->_questBits[QBIT_ORACLE_RECOVERS_WORN_BELT]);
    ASSERT_EQ(snick->dialogue_1_evt_id, 68u);
    ASSERT_TRUE(pParty->hasItem(ITEM_QUEST_WORN_BELT) || pParty->pPickedItem.itemId == ITEM_QUEST_WORN_BELT);

    ASSERT_TRUE(selectNpcEvent(game, snick, 68)); // The return topic refuses promotion before the physical sabotage.
    EXPECT_TRUE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_SABOTAGED]);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPartyReputation(), reputation);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE_HONORARY]);
    }
    if (pParty->pPickedItem.itemId == ITEM_QUEST_WORN_BELT)
        ASSERT_TRUE(pParty->pCharacters[0].inventory.add(pParty->takeHoldingItem()));
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    game.teleportTo(MAP_RED_DWARF_MINES, Vec3f(), 0);
    ASSERT_FALSE(pParty->PartyTimes.CounterEventValues[3].isValid());
    ASSERT_TRUE(clickCampaignChainEventFace(game, MAP_RED_DWARF_MINES, 383, 1, [] {
        return pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_SABOTAGED];
    }));
    EXPECT_TRUE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_SABOTAGED]);
    EXPECT_TRUE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_ORACLE_RECOVERS_WORN_BELT]);
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_WORN_BELT));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(pParty->PartyTimes.CounterEventValues[3].isValid());

    openSnickHouse(game, snick);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_TRUE(selectNpcEvent(game, snick, 68));
    EXPECT_FALSE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_ACTIVE]);
    EXPECT_TRUE(pParty->_questBits[QBIT_RED_DWARF_MINES_LIFT_SABOTAGED]);
    EXPECT_EQ(snick->dialogue_1_evt_id, 69u);
    EXPECT_EQ(pParty->GetGold(), gold + 7500);
    EXPECT_EQ(pParty->GetPartyReputation(), reputation - 5);
    for (int i : {0, 2}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, CLASS_WARRIOR_MAGE);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 30000);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE_HONORARY]);
    }
    for (int i : {1, 3}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 15000);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE]);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_WARRIOR_MAGE_HONORARY]);
    }

    std::array<uint64_t, 4> promotedExperience;
    for (int i = 0; i < 4; ++i)
        promotedExperience[i] = pParty->pCharacters[i].experience;
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    openSnickHouse(game, snick);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    EXPECT_FALSE(selectNpcEvent(game, snick, 68));
    EXPECT_EQ(pParty->GetGold(), gold + 7500);
    EXPECT_EQ(pParty->GetPartyReputation(), reputation - 5);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].experience, promotedExperience[i]);
}

GAME_TEST(MM7Promotions, RangerHunterRealDialoguePacket) {
    game.startNewGame();
    NPCData *sower = &pNPCStats->pNPCData[45];
    NPCData *faerieKing = &pNPCStats->pNPCData[52];
    ASSERT_EQ(sower->house, HOUSE_TULAREAN_FOREST_SOWER_RESIDENCE);
    ASSERT_EQ(sower->dialogue_1_evt_id, 79u);
    ASSERT_EQ(faerieKing->dialogue_1_evt_id, 83u);

    std::array initialClasses = {CLASS_RANGER, CLASS_KNIGHT, CLASS_RANGER, CLASS_SORCERER};
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; ++i) {
        pParty->pCharacters[i].classType = initialClasses[i];
        experience[i] = pParty->pCharacters[i].experience;
    }
    const int gold = pParty->GetGold();

    // The durable Kerrid route already proves the Hall Under the Hill audience face and Faerie King dialogue.
    // Exercise that real dialogue here without repeating the letter, food, pipe, and return transaction.
    pParty->_questBits.set(QBIT_FAERIE_PIPES_ACTIVE); // A nearby but wrong prerequisite must not unlock promotion 83.
    EXPECT_FALSE(openFaerieKingDialogue(game, faerieKing));
    EXPECT_FALSE(pParty->_questBits[QBIT_FAERIE_MOUND_ACTIVE]);
    EXPECT_EQ(pParty->GetGold(), gold);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER_HONORARY]);
    }
    openSowerHouse(game, sower);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_TRUE(selectNpcEvent(game, sower, 79));
    ASSERT_TRUE(pParty->_questBits[QBIT_FAERIE_MOUND_ACTIVE]);
    ASSERT_EQ(sower->dialogue_1_evt_id, 80u);
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    ASSERT_TRUE(openFaerieKingDialogue(game, faerieKing));
    ASSERT_TRUE(selectNpcEvent(game, faerieKing, 83));
    EXPECT_FALSE(pParty->_questBits[QBIT_FAERIE_MOUND_ACTIVE]);
    EXPECT_TRUE(pParty->_questBits[QBIT_FAERIE_PIPES_ACTIVE]);
    EXPECT_EQ(sower->dialogue_1_evt_id, 81u);
    EXPECT_EQ(faerieKing->dialogue_1_evt_id, 0u);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    for (int i : {0, 2}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, CLASS_HUNTER);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 30000);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER_HONORARY]);
    }
    for (int i : {1, 3}) {
        EXPECT_EQ(pParty->pCharacters[i].classType, initialClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, experience[i] + 15000);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER]);
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_HUNTER_HONORARY]);
    }

    std::array<uint64_t, 4> promotedExperience;
    for (int i = 0; i < 4; ++i)
        promotedExperience[i] = pParty->pCharacters[i].experience;
    leaveHouse(game);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    EXPECT_FALSE(openFaerieKingDialogue(game, faerieKing));
    EXPECT_EQ(pParty->GetGold(), gold);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].experience, promotedExperience[i]);
}

GAME_TEST(MM7Promotions, MarkhamVaseRequiresPhysicalPickup) {
    auto activeTape = tapes.questBit(QBIT_MARKHAM_VASE_ACTIVE);
    auto vaseTape = tapes.questBit(QBIT_MARKHAM_VASE_TAKEN);
    auto goldTape = tapes.gold();
    game.startNewGame();
    Character &thief = pParty->pCharacters[0];
    Character &knight = pParty->pCharacters[1];
    thief.classType = CLASS_THIEF;
    knight.classType = CLASS_KNIGHT;
    NPCData *lasker = findHouseNpc(HOUSE_ERATHIAN_SEWERS_MASTER_THIEF);
    ASSERT_NE(lasker, nullptr);
    unsigned int offerEvent = findNpcEvent(lasker, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_MARKHAM_VASE_ACTIVE);
    });
    ASSERT_NE(offerEvent, 0u);

    openLaskerHouse(game, lasker);
    test.startTaping();
    ASSERT_TRUE(selectNpcEvent(game, lasker, offerEvent));
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_ACTIVE]);
    unsigned int handInEvent = findNpcEvent(lasker, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_VASE);
    });
    ASSERT_NE(handInEvent, 0u);
    leaveHouse(game);
    openLaskerHouse(game, lasker);
    EXPECT_TRUE(selectNpcEvent(game, lasker, handInEvent)); // The visible return topic refuses the missing vase.
    EXPECT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_ACTIVE]);
    EXPECT_EQ(thief.classType, CLASS_THIEF);
    EXPECT_EQ(knight.classType, CLASS_KNIGHT);
    EXPECT_EQ(goldTape.delta(), 0);
    leaveHouse(game);

    game.teleportTo(MAP_LORD_MARKHAMS_MANOR, Vec3f(), 0);
    auto givesVase = [](int eventId) {
        return eventGrantsVase(engine->_localEventMap, eventId) || eventGrantsVase(engine->_globalEventMap, eventId);
    };
    auto vase = std::ranges::find_if(pLevelDecorations, [&givesVase](const LevelDecoration &decoration) {
        return decoration.uEventID != 0 && givesVase(decoration.uEventID);
    });
    ASSERT_NE(vase, pLevelDecorations.end());
    const int vaseId = vase - pLevelDecorations.begin();
    bool pointed = false;
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(300, 0, 0), 180}, std::pair{Vec3f(-300, 0, 0), 0},
             std::pair{Vec3f(0, 300, 0), 270}, std::pair{Vec3f(0, -300, 0), 90}}) {
        game.teleportTo(MAP_LORD_MARKHAMS_MANOR, vase->vPosition + offset, yaw);
        try {
            game.pointMouseAtDecoration(vaseId);
            pointed = true;
            break;
        } catch (const Exception &) {
        }
    }
    ASSERT_TRUE(pointed);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_TAKEN]);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_QUEST_VASE); // The fixed quest prop remains held for its return event.
    const uint64_t thiefExperience = thief.experience;
    const uint64_t knightExperience = knight.experience;

    openLaskerHouse(game, lasker);
    ASSERT_TRUE(selectNpcEvent(game, lasker, handInEvent));
    EXPECT_EQ(activeTape, tape(true, false));
    EXPECT_EQ(vaseTape, tape(false, true));
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_VASE));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(goldTape.delta(), 5000);
    EXPECT_EQ(thief.classType, CLASS_ROGUE);
    EXPECT_EQ(knight.classType, CLASS_KNIGHT);
    EXPECT_TRUE(thief._achievedAwardsBits[AWARD_PROMOTION_ROGUE]);
    EXPECT_TRUE(knight._achievedAwardsBits[AWARD_PROMOTION_ROGUE_HONORARY]);
    EXPECT_EQ(thief.experience - thiefExperience, 30000);
    EXPECT_EQ(knight.experience - knightExperience, 15000);
}

namespace {

constexpr std::array rogueCheckpointClasses = {CLASS_THIEF, CLASS_KNIGHT, CLASS_THIEF, CLASS_SORCERER};

void prepareMarkhamVaseCheckpoint(EngineController &game) {
    game.startNewGame();
    pParty->SetGold(checkpointGoldBaseline);
    for (int i = 0; i < 4; i++) {
        pParty->pCharacters[i].classType = rogueCheckpointClasses[i];
        pParty->pCharacters[i].experience = checkpointExperienceBaseline[i];
    }

    NPCData *lasker = findHouseNpc(HOUSE_ERATHIAN_SEWERS_MASTER_THIEF);
    ASSERT_NE(lasker, nullptr);
    const unsigned int offerEvent = findNpcEvent(lasker, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_MARKHAM_VASE_ACTIVE);
    });
    ASSERT_NE(offerEvent, 0u);
    openLaskerHouse(game, lasker);
    ASSERT_TRUE(selectNpcEvent(game, lasker, offerEvent));
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_ACTIVE]);
    leaveHouse(game);

    game.teleportTo(MAP_LORD_MARKHAMS_MANOR, Vec3f(), 0);
    auto vase = std::ranges::find_if(pLevelDecorations, [](const LevelDecoration &decoration) {
        return decoration.uEventID != 0 &&
               (eventGrantsVase(engine->_localEventMap, decoration.uEventID) ||
                eventGrantsVase(engine->_globalEventMap, decoration.uEventID));
    });
    ASSERT_NE(vase, pLevelDecorations.end());
    const int vaseId = vase - pLevelDecorations.begin();
    bool pointed = false;
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(300, 0, 0), 180}, std::pair{Vec3f(-300, 0, 0), 0},
             std::pair{Vec3f(0, 300, 0), 270}, std::pair{Vec3f(0, -300, 0), 90}}) {
        game.teleportTo(MAP_LORD_MARKHAMS_MANOR, vase->vPosition + offset, yaw);
        try {
            game.pointMouseAtDecoration(vaseId);
            pointed = true;
            break;
        } catch (const Exception &) {
        }
    }
    ASSERT_TRUE(pointed);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_TAKEN]);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_QUEST_VASE);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_LORD_MARKHAMS_MANOR);
}

} // namespace

GAME_TEST(MM7RogueCheckpoint, DISABLED_WriteMarkhamVase) {
    assertDisposableHeadlessProfile();
    ASSERT_FALSE(ufs->exists(checkpointSlot));
    prepareMarkhamVaseCheckpoint(game);
    ASSERT_FALSE(::testing::Test::HasFailure());
    game.runGameRoutine([] {
        saveGame(false, false, checkpointSlot, "Markham Vase Rogue checkpoint");
    });

    ASSERT_TRUE(ufs->exists(checkpointSlot));
    const Blob saved = ufs->read(checkpointSlot);
    ASSERT_GT(saved.size(), 1024u);
    ASSERT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(saved.data()), saved.size()),
        GameTitle::MM7, *pGames_LOD));
}

GAME_TEST(MM7RogueCheckpoint, DISABLED_ReloadMarkhamVaseAndPromote) {
    assertDisposableHeadlessProfile();
    ASSERT_TRUE(ufs->exists(checkpointSlot));
    const Blob saved = Blob::copy(ufs->read(checkpointSlot));
    ASSERT_GT(saved.size(), 1024u);

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, checkpointFileName, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    const int index = static_cast<int>(found - slots.begin());
    ASSERT_LT(index, 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", index));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, checkpointFileName);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick(2);

    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_LORD_MARKHAMS_MANOR);
    ASSERT_EQ(engine->_lastLoadedSaveFileName, checkpointFileName);
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_ACTIVE]);
    ASSERT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_TAKEN]);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_QUEST_VASE);
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_VASE));
    EXPECT_EQ(pParty->uNumGold, checkpointGoldBaseline);
    for (int i = 0; i < 4; i++) {
        EXPECT_EQ(pParty->pCharacters[i].classType, rogueCheckpointClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience, checkpointExperienceBaseline[i]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_ROGUE]);
        EXPECT_FALSE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_ROGUE_HONORARY]);
    }

    NPCData *lasker = findHouseNpc(HOUSE_ERATHIAN_SEWERS_MASTER_THIEF);
    ASSERT_NE(lasker, nullptr);
    const unsigned int handInEvent = findNpcEvent(lasker, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_VASE);
    });
    ASSERT_NE(handInEvent, 0u);
    openLaskerHouse(game, lasker);
    ASSERT_TRUE(selectNpcEvent(game, lasker, handInEvent));
    EXPECT_FALSE(pParty->_questBits[QBIT_MARKHAM_VASE_ACTIVE]);
    EXPECT_TRUE(pParty->_questBits[QBIT_MARKHAM_VASE_TAKEN]);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_VASE));
    EXPECT_EQ(pParty->uNumGold, checkpointGoldBaseline + 5000);
    for (int i = 0; i < 4; i++) {
        const bool promoted = rogueCheckpointClasses[i] == CLASS_THIEF;
        EXPECT_EQ(pParty->pCharacters[i].classType, promoted ? CLASS_ROGUE : rogueCheckpointClasses[i]);
        EXPECT_EQ(pParty->pCharacters[i].experience,
                  checkpointExperienceBaseline[i] + (promoted ? 30000 : 15000));
        EXPECT_EQ(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_ROGUE], promoted);
        EXPECT_EQ(pParty->pCharacters[i]._achievedAwardsBits[AWARD_PROMOTION_ROGUE_HONORARY], !promoted);
    }
    EXPECT_TRUE(ufs->read(checkpointSlot).str() == saved.str());
}

GAME_TEST(MM7SideQuests, LanternOfLightRequiresBarrowChest) {
    auto activeTape = tapes.questBit(QBIT_LANTERN_OF_LIGHT_ACTIVE);
    auto goldTape = tapes.gold();
    game.startNewGame();
    NPCData *tarin = findHouseNpcEvent(HOUSE_TEMPLE_HARMONDALE, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_LANTERN_OF_LIGHT_ACTIVE);
    });
    ASSERT_NE(tarin, nullptr);
    const unsigned int offerEvent = findNpcEvent(tarin, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_LANTERN_OF_LIGHT_ACTIVE);
    });
    ASSERT_NE(offerEvent, 0u);

    openTarinHouse(game, tarin);
    test.startTaping();
    ASSERT_TRUE(selectNpcEvent(game, tarin, offerEvent));
    ASSERT_TRUE(pParty->_questBits[QBIT_LANTERN_OF_LIGHT_ACTIVE]);
    const unsigned int handInEvent = findNpcEvent(tarin, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_LANTERN_OF_LIGHT);
    });
    ASSERT_NE(handInEvent, 0u);
    leaveHouse(game);
    openTarinHouse(game, tarin);
    ASSERT_TRUE(selectNpcEvent(game, tarin, handInEvent));
    EXPECT_TRUE(pParty->_questBits[QBIT_LANTERN_OF_LIGHT_ACTIVE]);
    EXPECT_EQ(goldTape.delta(), 0);
    for (const Character &character : pParty->pCharacters)
        EXPECT_FALSE(character._achievedAwardsBits[AWARD_HARMONDALE_RETURNED_LANTERN_OF_LIGHT]);
    leaveHouse(game);

    game.teleportTo(MAP_BARROW_II, Vec3f(), 0);
    auto chest = std::ranges::find_if(vChests, [](const Chest &candidate) {
        return !!candidate.inventory.find(ITEM_QUEST_LANTERN_OF_LIGHT);
    });
    ASSERT_NE(chest, vChests.end());
    const int chestId = chest - vChests.begin();
    auto chestFace = std::ranges::find_if(pIndoor->faces, [chestId](const BLVFace &face) {
        return face.Clickable() && engine->_localEventMap.hasEvent(face.eventId) &&
               std::ranges::any_of(engine->_localEventMap.function(face.eventId), [chestId](const EvtInstruction &instruction) {
                   return instruction.opcode == EVENT_OpenChest && instruction.data.chest_id == chestId;
               });
    });
    ASSERT_NE(chestFace, pIndoor->faces.end());
    for (int attempt = 0; attempt < 2 && current_screen_type != SCREEN_CHEST; attempt++) {
        Chest::open(chestId, Pid());
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    for (int i = 0; i < 40 && !pParty->hasItem(ITEM_QUEST_LANTERN_OF_LIGHT) &&
                        pParty->pPickedItem.itemId != ITEM_QUEST_LANTERN_OF_LIGHT; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasItem(ITEM_QUEST_LANTERN_OF_LIGHT) ||
                pParty->pPickedItem.itemId == ITEM_QUEST_LANTERN_OF_LIGHT);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; i++)
        experience[i] = pParty->pCharacters[i].experience;

    openTarinHouse(game, tarin);
    ASSERT_TRUE(selectNpcEvent(game, tarin, handInEvent));
    EXPECT_EQ(activeTape, tape(true, false));
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_LANTERN_OF_LIGHT));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(goldTape.delta(), 1000);
    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_HARMONDALE_RETURNED_LANTERN_OF_LIGHT]);
        EXPECT_EQ(pParty->pCharacters[i].experience - experience[i], 5000);
    }
}

GAME_TEST(MM7SideQuests, HaldarsRemainsRequireMazeChest) {
    auto activeTape = tapes.questBit(QBIT_HALDARS_REMAINS_ACTIVE);
    auto goldTape = tapes.gold();
    game.startNewGame();
    NPCData *mazim = findHouseNpcEvent(HOUSE_MOUNT_NIGHON_DUSKS_HOME, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_HALDARS_REMAINS_ACTIVE);
    });
    ASSERT_NE(mazim, nullptr);
    const unsigned int offerEvent = findNpcEvent(mazim, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_HALDARS_REMAINS_ACTIVE);
    });
    ASSERT_NE(offerEvent, 0u);

    openMazimHouse(game, mazim);
    test.startTaping();
    ASSERT_TRUE(selectNpcEvent(game, mazim, offerEvent));
    ASSERT_TRUE(pParty->_questBits[QBIT_HALDARS_REMAINS_ACTIVE]);
    const unsigned int handInEvent = findNpcEvent(mazim, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_HALDARS_REMAINS);
    });
    ASSERT_NE(handInEvent, 0u);
    leaveHouse(game);
    openMazimHouse(game, mazim);
    ASSERT_TRUE(selectNpcEvent(game, mazim, handInEvent));
    EXPECT_TRUE(pParty->_questBits[QBIT_HALDARS_REMAINS_ACTIVE]);
    EXPECT_EQ(goldTape.delta(), 0);
    for (const Character &character : pParty->pCharacters)
        EXPECT_FALSE(character._achievedAwardsBits[AWARD_NIGHON_RETRIEVED_HALDARS_REMAINS]);
    leaveHouse(game);

    game.teleportTo(MAP_MAZE, Vec3f(), 0);
    auto chest = std::ranges::find_if(vChests, [](const Chest &candidate) {
        return !!candidate.inventory.find(ITEM_QUEST_HALDARS_REMAINS);
    });
    ASSERT_NE(chest, vChests.end());
    const int chestId = chest - vChests.begin();
    auto chestFace = std::ranges::find_if(pIndoor->faces, [chestId](const BLVFace &face) {
        return face.Clickable() && engine->_localEventMap.hasEvent(face.eventId) &&
               std::ranges::any_of(engine->_localEventMap.function(face.eventId), [chestId](const EvtInstruction &instruction) {
                   return instruction.opcode == EVENT_OpenChest && instruction.data.chest_id == chestId;
               });
    });
    ASSERT_NE(chestFace, pIndoor->faces.end());
    for (int attempt = 0; attempt < 2 && current_screen_type != SCREEN_CHEST; attempt++) {
        Chest::open(chestId, Pid());
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    for (int i = 0; i < 40 && !pParty->hasItem(ITEM_QUEST_HALDARS_REMAINS) &&
                        pParty->pPickedItem.itemId != ITEM_QUEST_HALDARS_REMAINS; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasItem(ITEM_QUEST_HALDARS_REMAINS) ||
                pParty->pPickedItem.itemId == ITEM_QUEST_HALDARS_REMAINS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; i++)
        experience[i] = pParty->pCharacters[i].experience;

    openMazimHouse(game, mazim);
    ASSERT_TRUE(selectNpcEvent(game, mazim, handInEvent));
    EXPECT_EQ(activeTape, tape(true, false));
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_HALDARS_REMAINS));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(goldTape.delta(), 35000);
    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_NIGHON_RETRIEVED_HALDARS_REMAINS]);
        EXPECT_EQ(pParty->pCharacters[i].experience - experience[i], 50000);
    }
}

namespace {

void runParsonsQuillRoute(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                          bool useCheckpointBaseline = false) {
    auto letterTape = tapes.questBit(QBIT_THRUSH_LETTER_ACTIVE);
    auto quillTape = tapes.questBit(QBIT_PARSONS_QUILL_ACTIVE);
    auto goldTape = tapes.gold();
    leaveEmeraldIsland(game);
    if (useCheckpointBaseline) {
        pParty->SetGold(checkpointGoldBaseline);
        for (int i = 0; i < 4; i++)
            pParty->pCharacters[i].experience = checkpointExperienceBaseline[i];
    }
    NPCData *thrush = findHouseNpcEvent(HOUSE_ERATHIA_THRUSH_RESIDENCE, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_THRUSH_LETTER_ACTIVE);
    });
    ASSERT_NE(thrush, nullptr);
    const unsigned int offerEvent = findNpcEvent(thrush, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add) &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_THRUSH_LETTER_ACTIVE);
    });
    ASSERT_NE(offerEvent, 0u);

    openThrushHouse(game, thrush);
    const int initialReputation = pParty->GetPartyReputation();
    test.startTaping();
    ASSERT_TRUE(selectNpcEvent(game, thrush, offerEvent));
    EXPECT_TRUE(pParty->_questBits[QBIT_THRUSH_LETTER_ACTIVE]);
    EXPECT_TRUE(pParty->hasItem(ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH) ||
                pParty->pPickedItem.itemId == ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH);
    const unsigned int handInEvent = findNpcEvent(thrush, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_PARSONS_QUILL);
    });
    ASSERT_NE(handInEvent, 0u);
    leaveHouse(game);

    openThrushHouse(game, thrush);
    ASSERT_TRUE(selectNpcEvent(game, thrush, handInEvent)); // The visible return topic refuses the missing quill.
    EXPECT_TRUE(pParty->_questBits[QBIT_THRUSH_LETTER_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_PARSONS_QUILL_ACTIVE]);
    EXPECT_TRUE(pParty->hasItem(ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH) ||
                pParty->pPickedItem.itemId == ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH);
    EXPECT_EQ(goldTape.delta(), 0);
    for (const Character &character : pParty->pCharacters)
        EXPECT_FALSE(character._achievedAwardsBits[AWARD_ERATHIA_RETURNED_PARSONS_QUILL]);
    leaveHouse(game);

    auto markhamIt = std::ranges::find_if(pNPCStats->pNPCData, [](const NPCData &candidate) {
        std::array eventIds = {candidate.dialogue_1_evt_id, candidate.dialogue_2_evt_id, candidate.dialogue_3_evt_id,
                               candidate.dialogue_4_evt_id, candidate.dialogue_5_evt_id, candidate.dialogue_6_evt_id};
        return std::ranges::any_of(eventIds, [](unsigned int eventId) {
            return eventId != 0 && engine->_globalEventMap.hasEvent(eventId) &&
                   std::ranges::any_of(engine->_globalEventMap.function(eventId), [](const EvtInstruction &instruction) {
                       return instruction.opcode == EVENT_Subtract &&
                              instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
                              instruction.data.variable_descr.value ==
                                  std::to_underlying(ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH);
                   });
        });
    });
    ASSERT_NE(markhamIt, pNPCStats->pNPCData.end());
    NPCData *markham = &*markhamIt;
    const unsigned int exchangeEvent = findNpcEvent(markham, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Subtract && instruction.data.variable_descr.type == VAR_PlayerItemInHands &&
               instruction.data.variable_descr.value == std::to_underlying(ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH);
    });
    ASSERT_NE(exchangeEvent, 0u);
    openMarkhamManor(game, markham);
    ASSERT_TRUE(selectNpcEvent(game, markham, exchangeEvent));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_QUEST_PARSONS_QUILL);
    EXPECT_TRUE(pParty->_questBits[QBIT_PARSONS_QUILL_ACTIVE]);
    leaveHouse(game);

    std::array<uint64_t, 4> experience;
    for (int i = 0; i < 4; i++)
        experience[i] = pParty->pCharacters[i].experience;
    openThrushHouse(game, thrush);
    ASSERT_TRUE(selectNpcEvent(game, thrush, handInEvent));
    EXPECT_EQ(letterTape, tape(true, false));
    EXPECT_EQ(quillTape, tape(false, true, false));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(goldTape.delta(), 2000);
    EXPECT_EQ(pParty->GetPartyReputation() - initialReputation, -5);
    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_ERATHIA_RETURNED_PARSONS_QUILL]);
        EXPECT_EQ(pParty->pCharacters[i].experience - experience[i], 5000);
    }
}

} // namespace

GAME_TEST(MM7SideQuests, ParsonsQuillRequiresMarkhamExchange) {
    runParsonsQuillRoute(game, test, tapes);
}

GAME_TEST(MM7SideQuestCheckpoint, DISABLED_WriteParsonsQuill) {
    assertDisposableHeadlessProfile();
    ASSERT_FALSE(ufs->exists(checkpointSlot));
    runParsonsQuillRoute(game, test, tapes, true);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_FALSE(::testing::Test::HasFailure());
    leaveHouse(game);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_ERATHIA);
    game.runGameRoutine([] {
        saveGame(false, false, checkpointSlot, "Parsons' Quill regional checkpoint");
    });

    ASSERT_TRUE(ufs->exists(checkpointSlot));
    const Blob saved = ufs->read(checkpointSlot);
    ASSERT_GT(saved.size(), 1024u);
    ASSERT_TRUE(mm7::preflightNativeSaveStructure(
        std::span<const std::uint8_t>(static_cast<const std::uint8_t *>(saved.data()), saved.size()),
        GameTitle::MM7, *pGames_LOD));
}

GAME_TEST(MM7SideQuestCheckpoint, DISABLED_ReloadParsonsQuill) {
    assertDisposableHeadlessProfile();
    ASSERT_TRUE(ufs->exists(checkpointSlot));
    const Blob saved = Blob::copy(ufs->read(checkpointSlot));
    ASSERT_GT(saved.size(), 1024u);

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, checkpointFileName, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    const int index = static_cast<int>(found - slots.begin());
    ASSERT_LT(index, 7);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", index));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, checkpointFileName);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick(2);

    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_ERATHIA);
    ASSERT_EQ(engine->_lastLoadedSaveFileName, checkpointFileName);
    EXPECT_FALSE(pParty->_questBits[QBIT_THRUSH_LETTER_ACTIVE]);
    EXPECT_FALSE(pParty->_questBits[QBIT_PARSONS_QUILL_ACTIVE]);
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_LETTER_FROM_NORBERT_THRUSH));
    EXPECT_FALSE(pParty->hasItem(ITEM_QUEST_PARSONS_QUILL));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->uNumGold, checkpointGoldBaseline + 2000);
    EXPECT_EQ(pParty->GetPartyReputation(), -5);
    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(pParty->pCharacters[i]._achievedAwardsBits[AWARD_ERATHIA_RETURNED_PARSONS_QUILL]);
        EXPECT_EQ(pParty->pCharacters[i].experience, checkpointExperienceBaseline[i] + 5000);
    }
    EXPECT_TRUE(ufs->read(checkpointSlot).str() == saved.str());
}

GAME_TEST(MM7MinotaurCleric, CreationMartialMagicAndSaveLoad) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    ASSERT_TRUE(engine->resources()->hasMinotaurArt());
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Class56");
    game.tick(2);
    Character &character = pParty->pCharacters[0];
    ASSERT_EQ(character.classType, CLASS_MINOTAUR_CLERIC);
    EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
    EXPECT_EQ(character.uCurrentFace, 25);
    EXPECT_TRUE(character.pActiveSkills[SKILL_AXE]);
    EXPECT_TRUE(character.pActiveSkills[SKILL_BODY]);
    EXPECT_FALSE(character.pActiveSkills[SKILL_MACE]);
    for (int choice = 0; choice < 9; ++choice) {
        const Skill skill = character.GetSkillIdxByOrder(choice + 4);
        ASSERT_NE(skill, SKILL_INVALID);
        EXPECT_NE(minotaur::masteryCap(character.classType, skill), MASTERY_NONE);
    }
    EXPECT_EQ(character.GetSkillIdxByOrder(13), SKILL_INVALID);
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick(2);
    ASSERT_NE(character.GetSkillIdxByOrder(3), SKILL_INVALID);
    // Spend through the real creation rules after switching races discards the old race's allocation.
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &member : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                member.IncreaseAttribute(stat);
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(character.classType, CLASS_MINOTAUR_CLERIC);
    EXPECT_GT(character.GetMaxMana(), 0);
    const int baseHealth = character.GetMaxHealth();
    EXPECT_GT(baseHealth, 0);
    for (Class cls : {CLASS_MINOTAUR_CLERIC, CLASS_MINOTAUR_PRIEST, CLASS_MINOTAUR_LORD, CLASS_MINOTAUR_DARK_LORD}) {
        character.classType = cls;
        for (Skill skill : {SKILL_BODY, SKILL_MIND, SKILL_SPIRIT, SKILL_LIGHT, SKILL_DARK, SKILL_MEDITATION, SKILL_BLASTER})
            EXPECT_EQ(minotaur::masteryCap(cls, skill), minotaur::masteryCap(minotaur::clericClass(GameTitle::MM7, cls), skill));
        EXPECT_EQ(minotaur::masteryCap(cls, SKILL_AXE),
                  minotaur::martialRules().caps[cls >= CLASS_MINOTAUR_LORD][static_cast<int>(SKILL_AXE)]);
        EXPECT_EQ(minotaur::masteryCap(cls, SKILL_SHIELD), MASTERY_NONE);
        for (int value = static_cast<int>(SKILL_STAFF); value <= static_cast<int>(SKILL_PLATE); ++value) {
            const Skill skill = static_cast<Skill>(value);
            if (skill != SKILL_SHIELD)
                EXPECT_GE(minotaur::masteryCap(cls, skill), minotaur::masteryCap(minotaur::clericClass(GameTitle::MM7, cls), skill));
        }
        EXPECT_FALSE(localization->className(cls).empty());
        engine->config->gameplay.AttackPreferencesIncludePromotions.setValue(true);
        EXPECT_TRUE(character.matchesAttackPreference(ATTACK_PREFERENCE_CLERIC));
        EXPECT_FALSE(character.matchesAttackPreference(ATTACK_PREFERENCE_KNIGHT));
        engine->config->gameplay.AttackPreferencesIncludePromotions.setValue(false);
        EXPECT_EQ(character.matchesAttackPreference(ATTACK_PREFERENCE_CLERIC), cls == CLASS_MINOTAUR_CLERIC);
        engine->config->gameplay.AttackPreferencesIncludePromotions.setValue(true);
        character.setSkillValue(SKILL_MEDITATION, CombinedSkillValue(10, MASTERY_MASTER));
        const int minotaurMana = character.GetMaxMana();
        character.classType = minotaur::clericClass(GameTitle::MM7, cls);
        EXPECT_EQ(character.GetMaxMana(), minotaurMana);
        character.classType = cls;
    }
    EXPECT_EQ(minotaur::masteryCap(CLASS_MINOTAUR_LORD, SKILL_LIGHT), MASTERY_GRANDMASTER);
    EXPECT_EQ(minotaur::masteryCap(CLASS_MINOTAUR_DARK_LORD, SKILL_DARK), MASTERY_GRANDMASTER);
    character.uCurrentFace = 26;
    character.uVoiceID = 1;
    const Blob saved = game.saveGame();
    character.classType = CLASS_KNIGHT;
    game.loadGame(saved);
    EXPECT_EQ(character.classType, CLASS_MINOTAUR_DARK_LORD);
    EXPECT_EQ(character.uCurrentFace, 26);
    EXPECT_EQ(character.GetRaceName(), "Minotaur");
    EXPECT_EQ(pParty->pCharacters.size(), 4u);
}

GAME_TEST(MM7MinotaurCleric, PromotionScopeAndDisabledLoadPreservePrimary) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    EXPECT_FALSE(compareEvtVariable(character, VAR_Class, static_cast<int>(CLASS_CLERIC)));
    EXPECT_TRUE(compareEvtVariable(character, VAR_Class, static_cast<int>(CLASS_CLERIC), false, true));
    setEvtVariable(character, VAR_Class, static_cast<int>(CLASS_PRIEST), false, true);
    ASSERT_EQ(character.classType, CLASS_MINOTAUR_PRIEST);
    for (Class final : {CLASS_PRIEST_OF_SUN, CLASS_PRIEST_OF_MOON}) {
        character.classType = CLASS_MINOTAUR_PRIEST;
        setEvtVariable(character, VAR_Class, static_cast<int>(final), false, true);
        EXPECT_EQ(character.classType, minotaur::promotionClass(GameTitle::MM7, CLASS_MINOTAUR_PRIEST, final));
    }
    const Blob saved = game.saveGame();
    ufs->write("saves/minotaur-test.mm7", saved);
    character.classType = CLASS_KNIGHT;
    const std::string incumbent = engine->_lastLoadedSaveFileName;
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "0", 1);
    bool admitted = true;
    game.runGameRoutine([&] { admitted = loadGame("minotaur-test.mm7"); });
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "1", 1);
    EXPECT_FALSE(admitted);
    EXPECT_EQ(character.classType, CLASS_KNIGHT);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, incumbent);
    EXPECT_EQ(ufs->read("saves/minotaur-test.mm7").str(), saved.str());
    ufs->write("saves/!!!minotaur.mm7", saved);
    game.goToMainMenu();
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "0", 1);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    game.pressGuiButton("LoadMenu_Slot0");
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.tick(10);
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "1", 1);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, incumbent);
}

GAME_TEST(MM7MinotaurCleric, LordMagicUsesOrdinaryTeachersAndSkillInvestment) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    pParty->SetGold(1000000);
    NPCData teacher;
    for (const auto &[cls, skill] : std::array{std::pair{CLASS_MINOTAUR_LORD, SKILL_LIGHT},
                                              std::pair{CLASS_MINOTAUR_DARK_LORD, SKILL_DARK},
                                              std::pair{CLASS_MINOTAUR_LORD, SKILL_BODY},
                                              std::pair{CLASS_MINOTAUR_LORD, SKILL_MIND},
                                              std::pair{CLASS_MINOTAUR_LORD, SKILL_SPIRIT}}) {
        teacher.dialogue_1_evt_id = 200 + static_cast<int>(skill) * 3 + 2;
        character.classType = cls;
        character.setSkillValue(skill, CombinedSkillValue(9, MASTERY_MASTER));
        EXPECT_EQ(handleScriptedNPCTopicSelection(DIALOGUE_SCRIPTED_LINE_1, &teacher), DIALOGUE_MASTERY_TEACHER_OFFER);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        const int before = pParty->GetGold();
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(skill), CombinedSkillValue(9, MASTERY_MASTER));
        EXPECT_EQ(pParty->GetGold(), before);
        character.setSkillValue(skill, CombinedSkillValue(10, MASTERY_MASTER));
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(skill), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        EXPECT_LT(pParty->GetGold(), before);
    }
}

GAME_TEST(MM7MinotaurCleric, BodyArmorAllowedButHelmetsBootsAndShieldsStayHeld) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    for (Skill skill : {SKILL_LEATHER, SKILL_CHAIN, SKILL_PLATE, SKILL_SHIELD})
        character.setSkillValue(skill, CombinedSkillValue::novice());
    game.goToInventory(0);
    for (const auto &[slot, item] : std::array{std::pair{ITEM_SLOT_BOOTS, ITEM_LEATHER_BOOTS},
                                             std::pair{ITEM_SLOT_HELMET, ITEM_HORNED_HELM},
                                             std::pair{ITEM_SLOT_OFF_HAND, ITEM_GOBLIN_SHIELD}}) {
        character.inventory.clear();
        pParty->setHoldingItem(Item(item));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
        game.tick(2);
        EXPECT_EQ(pParty->pPickedItem.itemId, item);
        EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(item));
        EXPECT_FALSE(character.inventory.entry(slot));
        pParty->takeHoldingItem();
    }
    for (ItemId item : {ITEM_LEATHER_ARMOR, ITEM_CHAIN_MAIL, ITEM_PLATE_ARMOR}) {
        character.inventory.clear();
        pParty->setHoldingItem(Item(item));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
        game.tick(2);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_ARMOUR));
        EXPECT_EQ(character.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, item);
    }
}

GAME_TEST(MM7MinotaurCleric, RacialProfileLimitsCostsAndClassChoices) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Class56");
    game.tick(2);
    Character &character = pParty->pCharacters[0];
    for (Character &member : pParty->pCharacters)
        member.SetInitialStats();
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    constexpr std::array<int, 7> defaults = {13, 7, 11, 17, 9, 7, 9};
    constexpr std::array<int, 7> minima = {11, 5, 9, 15, 7, 5, 7};
    constexpr std::array<int, 7> maxima = {31, 15, 25, 29, 25, 15, 20};
    constexpr std::array<int, 7> gains = {2, 1, 1, 2, 1, 1, 1};
    constexpr std::array<int, 7> costs = {1, 2, 1, 1, 1, 2, 1};
    for (Attribute stat : allStatAttributes()) {
        const int i = static_cast<int>(stat);
        character.SetInitialStats();
        ASSERT_EQ(character._stats[stat], defaults[i]);
        character.IncreaseAttribute(stat);
        EXPECT_EQ(character._stats[stat], defaults[i] + gains[i]);
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50 - costs[i]);
        character.DecreaseAttribute(stat);
        EXPECT_EQ(character._stats[stat], defaults[i]);
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
        for (int n = 0; n < 100; ++n)
            character.DecreaseAttribute(stat);
        EXPECT_EQ(character._stats[stat], minima[i]);
        for (int n = 0; n < 100; ++n)
            character.IncreaseAttribute(stat);
        EXPECT_EQ(character._stats[stat], maxima[i]);
    }
    character.SetInitialStats();
    for (Class cls : {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER}) {
        character.ChangeClass(cls);
        EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
        for (Attribute stat : allStatAttributes())
            EXPECT_EQ(character._stats[stat], defaults[static_cast<int>(stat)]);
    }
    character.ChangeClass(CLASS_KNIGHT);
    character.uCurrentFace = 0;
    character.SetInitialStats();
    game.pressAndReleaseButton(BUTTON_LEFT, {14, 37});
    game.tick(2);
    EXPECT_EQ(character.uCurrentFace, 26);
    EXPECT_EQ(character.classType, CLASS_KNIGHT);
    EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
    EXPECT_EQ(character.uVoiceID, 1u);
    game.pressAndReleaseButton(BUTTON_LEFT, {79, 37});
    game.tick(2);
    EXPECT_EQ(character.uCurrentFace, 0);
    EXPECT_EQ(character.GetRace(), RACE_HUMAN);
    game.pressGuiButton("PartyCreation_Class56");
    game.tick(2);
    EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
    EXPECT_EQ(character.classType, CLASS_MINOTAUR_CLERIC);
    for (int n = 0; n < 2; ++n) {
        game.pressAndReleaseButton(BUTTON_LEFT, {79, 37});
        game.tick(2);
    }
    EXPECT_EQ(character.classType, CLASS_MINOTAUR_CLERIC);
    EXPECT_EQ(character.GetRace(), RACE_HUMAN);
}

GAME_TEST(MM7MinotaurCleric, MerchantMasterNeedsInvestmentAndPersonality) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    pParty->SetGold(1000000);
    NPCData teacher;
    teacher.dialogue_1_evt_id = 200 + static_cast<int>(SKILL_MERCHANT) * 3 + 1;
    for (Class cls : {CLASS_MINOTAUR_CLERIC, CLASS_MINOTAUR_PRIEST, CLASS_MINOTAUR_LORD, CLASS_MINOTAUR_DARK_LORD}) {
        character.classType = cls;
        EXPECT_EQ(minotaur::masteryCap(cls, SKILL_MERCHANT), MASTERY_MASTER);
        character._stats[ATTRIBUTE_PERSONALITY] = 49;
        character.setSkillValue(SKILL_MERCHANT, CombinedSkillValue(7, MASTERY_EXPERT));
        EXPECT_EQ(handleScriptedNPCTopicSelection(DIALOGUE_SCRIPTED_LINE_1, &teacher), DIALOGUE_MASTERY_TEACHER_OFFER);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        const int gold = pParty->GetGold();
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(SKILL_MERCHANT), CombinedSkillValue(7, MASTERY_EXPERT));
        EXPECT_EQ(pParty->GetGold(), gold);
        character._stats[ATTRIBUTE_PERSONALITY] = 50;
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(SKILL_MERCHANT), CombinedSkillValue(7, MASTERY_MASTER));
        EXPECT_LT(pParty->GetGold(), gold);
    }
}

GAME_TEST(MM7MinotaurCleric, NativeClassMinotaurRaceSurvivesSaveLoad) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    character.ChangeClass(CLASS_KNIGHT);
    character.uCurrentFace = 26;
    character.uVoiceID = 1;
    game.runGameRoutine([] { GameUI_LoadPlayerPortraitsAndVoices(); });
    const Blob saved = game.saveGame();
    character.uCurrentFace = 0;
    game.loadGame(saved);
    EXPECT_EQ(character.classType, CLASS_KNIGHT);
    EXPECT_EQ(character.uCurrentFace, 26);
    EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_LEATHER_BOOTS));
    character.uPrevFace = 26;
    character.uCurrentFace = 23;
    EXPECT_EQ(character.GetRace(), RACE_MINOTAUR);
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_LEATHER_BOOTS));
    character.uCurrentFace = 26;
    ufs->write("saves/minotaur-race.mm7", saved);
    character.classType = CLASS_CLERIC;
    character.uCurrentFace = 0;
    character.uPrevFace = 0;
    const std::string incumbent = engine->_lastLoadedSaveFileName;
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "0", 1);
    bool admitted = true;
    game.runGameRoutine([&] { admitted = loadGame("minotaur-race.mm7"); });
    ::setenv("ENROTH_MM7_MINOTAUR_CLERIC", "1", 1);
    EXPECT_FALSE(admitted);
    EXPECT_EQ(character.classType, CLASS_CLERIC);
    EXPECT_EQ(character.uCurrentFace, 0);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, incumbent);
    EXPECT_EQ(ufs->read("saves/minotaur-race.mm7").str(), saved.str());
    game.loadGame(saved);
    game.goToInventory(0);
    game.goToGame();
}

GAME_TEST(MM7MinotaurCleric, RotatedOffhandKeepsPixelsAndClickTarget) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    const RgbaImage original = engine->resources()->icon("item015");
    const RgbaImage rotated = engine->resources()->icon("mm7-minotaur-offhand/item015");
    EXPECT_EQ(rotated.size(), Sizei(original.height(), original.width()));
    EXPECT_EQ(engine->resources()->iconSize("mm7-minotaur-offhand/item015"), rotated.size());
    for (int y = 0; y < original.height(); ++y)
        for (int x = 0; x < original.width(); ++x)
            ASSERT_EQ(rotated[original.width() - 1 - x][y], original[y][x]);
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    character.inventory.clear();
    character.setSkillValue(SKILL_DAGGER, CombinedSkillValue(10, MASTERY_EXPERT));
    ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_CRUDE_AXE)));
    ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_OFF_HAND, Item(ITEM_DAGGER)));
    game.goToInventory(0);
    const int index = character.inventory.entry(ITEM_SLOT_OFF_HAND).index();
    Pointi clickable(-1, -1);
    for (int y = 0; y < 350 && clickable.x < 0; ++y)
        for (int x = 470; x < 640; ++x)
            if (equipmentHitMap.query({x, y}, -1) == index) {
                clickable = {x, y};
                break;
            }
    ASSERT_GE(clickable.x, 0);
    game.pressAndReleaseButton(BUTTON_LEFT, clickable);
    game.tick(2);
    EXPECT_FALSE(character.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_DAGGER);
    ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_EQ(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, ITEM_CRUDE_AXE);
}

GAME_TEST(MM7MinotaurCleric, DwarfGoblinEquipmentKeepsSkillAndAlignmentRequirements) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    character.inventory.clear();
    game.goToInventory(0);
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_ELFBANE));
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_FORGE_GAUNTLETS));
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_ELVEN_CHAINMAIL));
    const Skill weaponSkill = Item(ITEM_ARTIFACT_ELFBANE).skill();
    EXPECT_NE(minotaur::masteryCap(character.classType, weaponSkill), MASTERY_NONE);
    character.setSkillValue(weaponSkill, CombinedSkillValue());
    pParty->setHoldingItem(Item(ITEM_ARTIFACT_ELFBANE));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_ARTIFACT_ELFBANE);
    EXPECT_FALSE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
    character.setSkillValue(weaponSkill, CombinedSkillValue::novice());
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_EQ(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, ITEM_ARTIFACT_ELFBANE);
    pParty->setHoldingItem(Item(ITEM_ARTIFACT_FORGE_GAUNTLETS));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_GAUNTLETS));
    EXPECT_EQ(character.inventory.entry(ITEM_SLOT_GAUNTLETS)->itemId, ITEM_ARTIFACT_FORGE_GAUNTLETS);
    pParty->alignment = PartyAlignment_Good;
    pParty->_questBits.set(QBIT_LIGHT_PATH);
    pParty->_questBits.reset(QBIT_DARK_PATH);
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_RELIC_ETHRICS_STAFF));
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_RELIC_JUSTICE));
    pParty->alignment = PartyAlignment_Evil;
    pParty->_questBits.set(QBIT_DARK_PATH);
    pParty->_questBits.reset(QBIT_LIGHT_PATH);
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_RELIC_ETHRICS_STAFF));
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_RELIC_JUSTICE));
    character.classType = CLASS_KNIGHT;
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_ELFBANE));
    EXPECT_TRUE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_FORGE_GAUNTLETS));
    character.uCurrentFace = 0;
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_ELFBANE));
    EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(ITEM_ARTIFACT_FORGE_GAUNTLETS));
}

GAME_TEST(MM7MinotaurCleric, RepairMasterNeedsTrainingAndStopsBeforeGrandmaster) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Minotaur Cleric and native MM8 rule tables";
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(CLASS_MINOTAUR_CLERIC);
    pParty->SetGold(1000000);
    NPCData teacher;
    teacher.dialogue_1_evt_id = 200 + static_cast<int>(SKILL_REPAIR) * 3 + 1;
    for (Class cls : {CLASS_MINOTAUR_CLERIC, CLASS_MINOTAUR_PRIEST, CLASS_MINOTAUR_LORD, CLASS_MINOTAUR_DARK_LORD}) {
        character.classType = cls;
        EXPECT_EQ(minotaur::masteryCap(cls, SKILL_REPAIR), MASTERY_MASTER);
        EXPECT_EQ(minotaur::masteryCap(cls, SKILL_MERCHANT), MASTERY_MASTER);
        character.setSkillValue(SKILL_REPAIR, CombinedSkillValue(6, MASTERY_EXPERT));
        EXPECT_EQ(handleScriptedNPCTopicSelection(DIALOGUE_SCRIPTED_LINE_1, &teacher), DIALOGUE_MASTERY_TEACHER_OFFER);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        const int gold = pParty->GetGold();
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(SKILL_REPAIR), CombinedSkillValue(6, MASTERY_EXPERT));
        EXPECT_EQ(pParty->GetGold(), gold);
        character.setSkillValue(SKILL_REPAIR, CombinedSkillValue(7, MASTERY_EXPERT));
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(SKILL_REPAIR), CombinedSkillValue(7, MASTERY_MASTER));
        EXPECT_LT(pParty->GetGold(), gold);
        character.setSkillValue(SKILL_REPAIR, CombinedSkillValue(10, MASTERY_MASTER));
        teacher.dialogue_1_evt_id = 200 + static_cast<int>(SKILL_REPAIR) * 3 + 2;
        handleScriptedNPCTopicSelection(DIALOGUE_SCRIPTED_LINE_1, &teacher);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        const int beforeGrandmaster = pParty->GetGold();
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        EXPECT_EQ(character.getSkillValue(SKILL_REPAIR), CombinedSkillValue(10, MASTERY_MASTER));
        EXPECT_EQ(pParty->GetGold(), beforeGrandmaster);
        teacher.dialogue_1_evt_id = 200 + static_cast<int>(SKILL_REPAIR) * 3 + 1;
    }
}

GAME_TEST(MM7CustomParty, CreationEquipmentCastingAndSaveLoad) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) || !minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Dragoon and Minotaur Cleric";
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    constexpr std::array classes = {CLASS_THIEF, CLASS_DRAGOON, CLASS_SORCERER, CLASS_MINOTAUR_CLERIC};
    constexpr std::array races = {RACE_HUMAN, RACE_ELF, RACE_ELF, RACE_MINOTAUR};
    constexpr std::array keys = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2,
                                 PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4};
    for (int i = 0; i < 4; ++i) {
        SCOPED_TRACE(i);
        game.pressAndReleaseKey(keys[i]);
        game.tick(2);
        game.pressGuiButton(fmt::format("PartyCreation_Class{}", static_cast<int>(classes[i])));
        game.tick(2);
        Character &member = pParty->pCharacters[i];
        for (int n = 0; n < 22 && member.GetRace() != races[i]; ++n) {
            game.pressAndReleaseButton(BUTTON_LEFT, {79 + 159 * i, 37});
            game.tick(2);
        }
        ASSERT_EQ(member.GetRace(), races[i]);
        ASSERT_EQ(member.classType, classes[i]);
        // Select the requested hybrid packages through the real nine-choice interface.
        if (i == 1 || i == 3) {
            const std::array wanted = i == 1 ? std::array{SKILL_WATER, SKILL_PLATE} : std::array{SKILL_LEARNING, SKILL_MIND};
            for (Skill skill : wanted) {
                int choice = 0;
                while (choice < 9 && member.GetSkillIdxByOrder(choice + 4) != skill)
                    ++choice;
                ASSERT_LT(choice, 9);
                game.pressGuiButton(fmt::format("PartyCreation_Skill{}", choice));
                game.tick(2);
                ASSERT_TRUE(member.getSkillValue(skill));
            }
        } else {
            for (int choice = 0; choice < 9 && member.GetSkillIdxByOrder(3) == SKILL_INVALID; ++choice) {
                game.pressGuiButton(fmt::format("PartyCreation_Skill{}", choice));
                game.tick(2);
            }
        }
        ASSERT_NE(member.GetSkillIdxByOrder(3), SKILL_INVALID);
    }
    for (Character &member : pParty->pCharacters)
        member.SetInitialStats();
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &member : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                member.IncreaseAttribute(stat);
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(pParty->pCharacters[1].getSkillValue(SKILL_SPEAR));
    EXPECT_TRUE(pParty->pCharacters[1].getSkillValue(SKILL_AIR));
    EXPECT_TRUE(pParty->pCharacters[3].getSkillValue(SKILL_AXE));
    EXPECT_TRUE(pParty->pCharacters[3].getSkillValue(SKILL_BODY));
    for (int i : {1, 3}) {
        Character &member = pParty->pCharacters[i];
        EXPECT_GT(member.GetMaxHealth(), 0);
        EXPECT_GT(member.GetMaxMana(), 0);
        member.inventory.clear();
        game.goToInventory(i);
        pParty->setHoldingItem(Item(i == 1 ? ITEM_PLATE_ARMOR : ITEM_CRUDE_AXE));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
        game.tick(2);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(member.inventory.entry(i == 1 ? ITEM_SLOT_ARMOUR : ITEM_SLOT_MAIN_HAND));
        game.goToGame();
    }
    // Use learned level-one spells through the spellbook without AllMagic or free mana.
    for (const auto &[index, spell] : std::array{std::pair{1, SPELL_AIR_WIZARD_EYE}, std::pair{3, SPELL_BODY_PROTECTION_FROM_BODY}}) {
        Character &caster = pParty->pCharacters[index];
        caster.bHaveSpell[spell] = true;
        caster.mana = caster.GetMaxMana();
        caster.timeToRecovery = Duration();
        const int before = caster.mana;
        game.castSpell(index, spell);
        game.tick(2);
        EXPECT_LT(caster.mana, before);
    }
    std::array<int, 4> health;
    std::array<int, 4> mana;
    for (int i = 0; i < 4; ++i) {
        health[i] = pParty->pCharacters[i].health;
        mana[i] = pParty->pCharacters[i].mana;
    }
    const Blob saved = game.saveGame();
    game.goToMainMenu();
    game.loadGame(saved);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(pParty->pCharacters[i].classType, classes[i]);
        EXPECT_EQ(pParty->pCharacters[i].GetRace(), races[i]);
        EXPECT_EQ(pParty->pCharacters[i].health, health[i]);
        EXPECT_EQ(pParty->pCharacters[i].mana, mana[i]);
    }
}

GAME_TEST(MM7CustomParty, FinalCapsUseVanillaTeachersAndPathRestrictions) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) || !minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Dragoon and Minotaur Cleric";
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &member = pParty->pCharacters[0];
    pParty->SetGold(10000000);
    const std::array dragoonCaps = {std::pair{SKILL_SPEAR, MASTERY_GRANDMASTER},
        std::pair{SKILL_PLATE, MASTERY_GRANDMASTER}, std::pair{SKILL_ARMSMASTER, MASTERY_GRANDMASTER},
        std::pair{SKILL_REPAIR, MASTERY_MASTER}, std::pair{SKILL_BOW, MASTERY_EXPERT},
        std::pair{SKILL_LEARNING, MASTERY_EXPERT}, std::pair{SKILL_AIR, MASTERY_GRANDMASTER},
        std::pair{SKILL_WATER, MASTERY_GRANDMASTER}};
    const std::array minotaurCaps = {std::pair{SKILL_AXE, MASTERY_GRANDMASTER}, std::pair{SKILL_MACE, MASTERY_MASTER},
        std::pair{SKILL_PLATE, MASTERY_MASTER}, std::pair{SKILL_CHAIN, MASTERY_MASTER},
        std::pair{SKILL_ARMSMASTER, MASTERY_GRANDMASTER}, std::pair{SKILL_REPAIR, MASTERY_MASTER},
        std::pair{SKILL_MERCHANT, MASTERY_MASTER}, std::pair{SKILL_LEARNING, MASTERY_MASTER},
        std::pair{SKILL_BODYBUILDING, MASTERY_MASTER}, std::pair{SKILL_MEDITATION, MASTERY_MASTER},
        std::pair{SKILL_SPIRIT, MASTERY_GRANDMASTER}, std::pair{SKILL_MIND, MASTERY_GRANDMASTER},
        std::pair{SKILL_BODY, MASTERY_GRANDMASTER}, std::pair{SKILL_BOW, MASTERY_EXPERT}};
    auto train = [&](Skill skill, Mastery cap) {
        SCOPED_TRACE(fmt::format("class={} skill={}", static_cast<int>(member.classType), static_cast<int>(skill)));
        EXPECT_EQ(minotaur::masteryCap(member.classType, skill), cap);
        const int event = 200 + static_cast<int>(skill) * 3 + static_cast<int>(cap) - 2;
        auto teacher = std::ranges::find_if(pNPCStats->pNPCData, [event](const NPCData &npc) {
            return npc.dialogue_1_evt_id == event || npc.dialogue_2_evt_id == event || npc.dialogue_3_evt_id == event ||
                   npc.dialogue_4_evt_id == event || npc.dialogue_5_evt_id == event || npc.dialogue_6_evt_id == event;
        });
        ASSERT_NE(teacher, pNPCStats->pNPCData.end());
        const std::array events = {teacher->dialogue_1_evt_id, teacher->dialogue_2_evt_id, teacher->dialogue_3_evt_id,
                                   teacher->dialogue_4_evt_id, teacher->dialogue_5_evt_id, teacher->dialogue_6_evt_id};
        DialogueId line = static_cast<DialogueId>(static_cast<int>(DIALOGUE_SCRIPTED_LINE_1) +
            (std::ranges::find(events, event) - events.begin()));
        const int level = cap == MASTERY_EXPERT ? 4 : cap == MASTERY_MASTER ? 7 : 10;
        const Mastery previous = static_cast<Mastery>(static_cast<int>(cap) - 1);
        member.setSkillValue(skill, CombinedSkillValue(level - 1, previous));
        ASSERT_EQ(handleScriptedNPCTopicSelection(line, &*teacher), DIALOGUE_MASTERY_TEACHER_OFFER);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &*teacher);
        const int gold = pParty->GetGold();
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &*teacher);
        EXPECT_EQ(member.getSkillValue(skill), CombinedSkillValue(level - 1, previous));
        EXPECT_EQ(pParty->GetGold(), gold);
        member.setSkillValue(skill, CombinedSkillValue(level, previous));
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &*teacher);
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &*teacher);
        EXPECT_EQ(member.getSkillValue(skill), CombinedSkillValue(level, cap));
        EXPECT_LT(pParty->GetGold(), gold);
    };
    for (Class cls : {CLASS_DRAGON_KNIGHT, CLASS_DREAD_LANCER, CLASS_MINOTAUR_LORD, CLASS_MINOTAUR_DARK_LORD}) {
        member.classType = cls;
        for (Attribute stat : allStatAttributes())
            member._stats[stat] = 50; // Ordinary Master Merchant, Learning and Bodybuilding prerequisites.
        if (minotaur::isMM7Class(cls)) {
            for (const auto &[skill, cap] : minotaurCaps)
                train(skill, cap);
            for (Skill skill : {SKILL_AIR, SKILL_WATER})
                EXPECT_EQ(minotaur::masteryCap(cls, skill), MASTERY_NONE);
        } else {
            for (const auto &[skill, cap] : dragoonCaps)
                train(skill, cap);
            for (Skill skill : {SKILL_SPIRIT, SKILL_MIND, SKILL_BODY})
                EXPECT_EQ(minotaur::masteryCap(cls, skill), MASTERY_NONE);
        }
        const bool light = cls == CLASS_DRAGON_KNIGHT || cls == CLASS_MINOTAUR_LORD;
        pParty->_questBits.set(QBIT_LIGHT_PATH, light);
        pParty->_questBits.set(QBIT_DARK_PATH, !light);
        EXPECT_EQ(minotaur::masteryCap(cls, light ? SKILL_DARK : SKILL_LIGHT), MASTERY_NONE);
        train(light ? SKILL_LIGHT : SKILL_DARK, minotaur::isMM7Class(cls) ? MASTERY_GRANDMASTER : MASTERY_EXPERT);
    }
}

GAME_TEST(MM7CustomParty, EarlyBowAndLearningUseEmeraldIslandVendors) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) || !minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Dragoon and Minotaur Cleric";
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    constexpr std::array classes = {CLASS_THIEF, CLASS_DRAGOON, CLASS_SORCERER, CLASS_MINOTAUR_CLERIC};
    pParty->SetGold(10000);
    for (int i = 0; i < 4; ++i) {
        Character &member = pParty->pCharacters[i];
        member.ChangeClass(classes[i]);
        member.setSkillValue(SKILL_BOW, CombinedSkillValue::none());
        member.setSkillValue(SKILL_LEARNING, CombinedSkillValue::none());
        member._achievedAwardsBits.set(AWARD_MEMBERSHIP_FIRE_GUILD);
    }
    game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(13510, 4480, 128), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_WEAPON_SHOP_EMERALD_ISLAND);
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick();
    const auto options = window_SpeakInHouse->listDialogueOptions();
    auto bow = std::ranges::find(options, DIALOGUE_LEARN_BOW);
    ASSERT_NE(bow, options.end());
    for (int i = 0; i < 4; ++i) {
        pParty->setActiveCharacterIndex(i);
        game.tick();
        const int gold = pParty->GetGold();
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", bow - options.begin()));
        game.tick();
        EXPECT_EQ(pParty->pCharacters[i].getSkillValue(SKILL_BOW), CombinedSkillValue::novice());
        EXPECT_LT(pParty->GetGold(), gold);
    }
    leaveHouse(game);
    game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(2386, 9696, 960), 180);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_FIRE_GUILD_EMERALD_ISLAND);
    for (int i = 0; i < 4; ++i) {
        pParty->setActiveCharacterIndex(i);
        game.tick();
        const int gold = pParty->GetGold();
        game.pressGuiButton("HouseDialogue_Option2");
        game.tick();
        EXPECT_EQ(pParty->pCharacters[i].getSkillValue(SKILL_LEARNING), CombinedSkillValue::novice());
        EXPECT_LT(pParty->GetGold(), gold);
    }
    leaveHouse(game);
}

GAME_TEST(MM7CustomParty, EligibleSchoolsBuySkillsAndReadGuildSpellbooks) {
    if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) || !minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires Dragoon and Minotaur Cleric";
    engine->config->debug.NoMargaret.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    pParty->SetGold(1000000);
    struct Visit { Class cls; Skill skill; HouseId house; MapId map; };
    for (const Visit &visit : std::array{
            Visit{CLASS_DRAGOON, SKILL_AIR, HOUSE_AIR_GUILD_EMERALD_ISLAND, MAP_EMERALD_ISLAND},
            Visit{CLASS_DRAGOON, SKILL_WATER, HOUSE_WATER_GUILD_HARMONDALE, MAP_HARMONDALE},
            Visit{CLASS_DRAGON_KNIGHT, SKILL_LIGHT, HOUSE_LIGHT_GUILD_BRACADA_DESERT, MAP_BRACADA_DESERT},
            Visit{CLASS_DREAD_LANCER, SKILL_DARK, HOUSE_DARK_GUILD_DEYJA, MAP_DEYJA},
            Visit{CLASS_MINOTAUR_CLERIC, SKILL_SPIRIT, HOUSE_SPIRIT_GUILD_EMERALD_ISLAND, MAP_EMERALD_ISLAND},
            Visit{CLASS_MINOTAUR_CLERIC, SKILL_MIND, HOUSE_MIND_GUILD_HARMONDALE, MAP_HARMONDALE},
            Visit{CLASS_MINOTAUR_CLERIC, SKILL_BODY, HOUSE_BODY_GUILD_EMERALD_ISLAND, MAP_EMERALD_ISLAND},
            Visit{CLASS_MINOTAUR_LORD, SKILL_LIGHT, HOUSE_LIGHT_GUILD_CELESTE, MAP_CELESTE},
            Visit{CLASS_MINOTAUR_DARK_LORD, SKILL_DARK, HOUSE_DARK_GUILD_PIT, MAP_PIT}}) {
        SCOPED_TRACE(fmt::format("class={} house={}", static_cast<int>(visit.cls), static_cast<int>(visit.house)));
        Character &member = pParty->pCharacters[0];
        member.classType = visit.cls;
        member.inventory.clear();
        member.setSkillValue(visit.skill, CombinedSkillValue::none());
        member._achievedAwardsBits.set(membershipAwardForGuild(visit.house));
        pParty->_questBits.set(QBIT_LIGHT_PATH, visit.skill != SKILL_DARK);
        pParty->_questBits.set(QBIT_DARK_PATH, visit.skill == SKILL_DARK);
        pParty->playing_time = Time::fromDays(pParty->GetPlayingTime().toDays() + 1) +
            Duration::fromHours(houseTable[visit.house].uOpenTime) + Duration::fromMinutes(30);
        if (engine->_currentLoadedMapId != visit.map) {
            game.runGameRoutine([&] {
                engine->_pendingTransition = MapDestination(visit.map, MAP_START_POINT_PARTY);
                engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
                uGameState = GAME_STATE_CHANGE_LOCATION;
                onMapLeave();
            });
            game.tick();
            game.skipLoadingScreen();
        }
        const auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
        std::vector<std::pair<Vec3f, int>> doors;
        for (const BLVFace &face : faces)
            if (face.Clickable() && eventOpensHouse(face.eventId, visit.house))
                doors.push_back(approachFace(face));
        ASSERT_FALSE(doors.empty());
        for (const auto &[position, yaw] : doors) {
            game.teleportTo(visit.map, position, yaw);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            if (current_screen_type == SCREEN_HOUSE)
                break;
        }
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_EQ(window_SpeakInHouse->houseId(), visit.house);
        const int skillGold = pParty->GetGold();
        game.pressGuiButton("HouseDialogue_Option1");
        game.tick();
        ASSERT_EQ(member.getSkillValue(visit.skill), CombinedSkillValue::novice());
        EXPECT_LT(pParty->GetGold(), skillGold);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick();
        const ItemId book = pParty->spellBooksInGuilds[visit.house][0].itemId;
        ASSERT_NE(book, ITEM_NULL);
        const int bookGold = pParty->GetGold();
        game.pressAndReleaseButton(BUTTON_LEFT, {34, 92});
        game.tick();
        EXPECT_LT(pParty->GetGold(), bookGold);
        ASSERT_EQ(pParty->spellBooksInGuilds[visit.house][0].itemId, ITEM_NULL);
        ASSERT_FALSE(member.inventory.entries(book).empty());
        const Item bought = member.inventory.take(*member.inventory.entries(book).begin());
        leaveHouse(game);
        const SpellId spell = spellForSpellbook(book);
        member.bHaveSpell[spell] = false;
        member.setSkillValue(visit.skill, CombinedSkillValue(10, minotaur::masteryCap(visit.cls, visit.skill)));
        pParty->setHoldingItem(bought);
        game.runGameRoutine([&] { member.useItem(0, true); });
        game.tick();
        EXPECT_TRUE(member.bHaveSpell[spell]);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
}
