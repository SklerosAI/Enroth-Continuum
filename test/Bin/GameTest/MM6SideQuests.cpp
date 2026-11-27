#include "MM6SideQuests.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6HirelingEvent.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"

#include "Utility/Exception.h"

#include "MM6CampaignChain.h"

void startMM6SideQuestGame(EngineController &game) {
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static void walkOntoPlate(EngineController &game, const BLVFace &plate, std::function<float(Vec3f)> floorZ, std::function<bool()> onPlate) {
    // Stands on the floor past one edge of the plate, facing it, and walks onto it. A plate that fills a room is
    // reached through the room's doorway, so the party tries points along each edge and further out.
    const Vec3f center = plate.boundingBox.center();
    const Vec3f halfSize((plate.boundingBox.x2 - plate.boundingBox.x1) / 2, (plate.boundingBox.y2 - plate.boundingBox.y1) / 2, 0);
    for (int margin : {64, 160, 320}) {
        for (float along : {0.0f, -0.4f, 0.4f, -0.2f, 0.2f}) {
            for (Vec3f direction : {Vec3f(0, -1, 0), Vec3f(-1, 0, 0), Vec3f(0, 1, 0), Vec3f(1, 0, 0)}) {
                const Vec3f side(direction.y, direction.x, 0);
                Vec3f start = center + (std::abs(direction.x) * halfSize.x + std::abs(direction.y) * halfSize.y + margin) * direction +
                              2 * along * (std::abs(side.x) * halfSize.x + std::abs(side.y) * halfSize.y) * side;
                start.z = floorZ(start);
                if (start.z <= -29000)
                    continue; // No floor there.
                game.teleportTo(engine->_currentLoadedMapId, start, std::lround(std::atan2(-direction.y, -direction.x) * 180 / std::numbers::pi));
                if (onPlate())
                    continue; // Another plate of the event lies there.
                game.pressKey(PlatformKey::KEY_UP);
                for (int i = 0; i < 40 && !onPlate(); i++)
                    game.tick();
                game.releaseKey(PlatformKey::KEY_UP);
                if (onPlate())
                    return;
            }
        }
    }
    FAIL() << "No way to walk onto the plate of event " << plate.eventId;
}

void useMM6SideQuestOutdoorEvent(EngineController &game, std::string_view mapName, int eventId) {
    const MapId map = pMapTable->GetMapInfo(mapName);
    if (engine->_currentLoadedMapId != map)
        game.teleportTo(map, Vec3f(0, 0, 0), 0);
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.eventId == eventId && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f) {
            walkOntoPlate(game, face, [](Vec3f position) { return pOutdoor->pTerrain.heightByPos(position); },
                          [eventId] { return pParty->floor_face_id >= 0 && pOutdoor->faces[pParty->floor_face_id].eventId == eventId; });
            return;
        }
    }
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.eventId != eventId || std::abs(face.facePlane.normal.z) > 0.2f) // Tent doors lean back a little.
            continue;
        for (int distance : {150, 100, 250}) {
            Vec3f position = face.boundingBox.center() + distance * face.facePlane.normal;
            position.z = face.boundingBox.z1;
            game.teleportTo(map, position, std::lround(std::atan2(-face.facePlane.normal.y, -face.facePlane.normal.x) * 180 / std::numbers::pi));
            game.tick();
            const Pid target = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;
            if (target.type() != OBJECT_Face || pOutdoor->face(target).eventId != eventId)
                continue;
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            return;
        }
    }
    for (size_t i = 0; i < pLevelDecorations.size(); i++) {
        if (pLevelDecorations[i].uEventID != eventId)
            continue;
        game.teleportTo(map, pLevelDecorations[i].vPosition - Vec3f(0, 200, 0), 90, -20);
        game.tick(); // The party lands, and the decoration gets drawn.
        game.pointMouseAtDecoration(i);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    FAIL() << "Nothing of event " << eventId << " on " << mapName << " that Space or a click reaches";
}

void askMM6SideQuestNpc(EngineController &game, std::string_view mapName, int doorEvent, int npcId, int topicEvent) {
    useMM6SideQuestOutdoorEvent(game, mapName, doorEvent);
    if (current_screen_type == SCREEN_INPUT_BLV) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE) << mapName << " event " << doorEvent;
    talkToMM6CampaignChainNpc(game, npcId);
    ASSERT_TRUE(selectMM6CampaignChainTopic(game, topicEvent)) << "NPC " << npcId << " has no topic " << topicEvent;
    leaveMM6CampaignChainHouse(game);
}

void selectMM6SideQuestDialogueTopic(EngineController &game, int topicEvent) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const NPCData &npc = pNPCStats->pNPCData[speakingNpcId];
    const unsigned events[] = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                               npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
    for (GUIButton *button : pDialogueWindow->vButtons) {
        const int slot = static_cast<int>(button->msg_param) - std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
        if (button->id.starts_with("NpcDialogue_Option") && slot >= 0 && slot < std::ssize(events) &&
            events[slot] == static_cast<unsigned>(topicEvent)) {
            game.pressAndReleaseButton(BUTTON_LEFT, button->rect.center());
            game.tick();
            return;
        }
    }
    FAIL() << "NPC " << speakingNpcId << " has no topic " << topicEvent;
}

void closeMM6SideQuestDialogue(EngineController &game) {
    for (int i = 0; i < 5 && current_screen_type != SCREEN_GAME; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void enterMM6SideQuestDungeon(EngineController &game, std::string_view mapName, int doorEvent, std::string_view dungeonName) {
    useMM6SideQuestOutdoorEvent(game, mapName, doorEvent);
    confirmMM6CampaignChainTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(dungeonName));
}

static bool useIndoorDecoration(EngineController &game, int decorationId) {
    // Stands on the floor on one side of the decoration, looks at it and presses Space, or clicks it when Space doesn't
    // reach it.
    const Vec3f target = pLevelDecorations[decorationId].vPosition;
    for (int distance : {150, 250, 100, 400}) {
        for (Vec3f direction : {Vec3f(0, -1, 0), Vec3f(-1, 0, 0), Vec3f(0, 1, 0), Vec3f(1, 0, 0)}) {
            Vec3f position = target + distance * direction;
            int sectorId = 0;
            position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
            if (position.z <= -29000)
                continue;
            const int yaw = std::lround(std::atan2(-direction.y, -direction.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, position, yaw, -20);
            game.tick(); // The decoration gets drawn.
            const Pid target = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;
            if (target == Pid(OBJECT_Decoration, decorationId)) {
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                return true;
            }
            try {
                game.pointMouseAtDecoration(decorationId);
            } catch (const Exception &) {
                continue; // Out of sight from here.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return true;
        }
    }
    return false;
}

static bool clickIndoorEventFloor(EngineController &game, int eventId) {
    // Stands next to a face of the event that lies flat or slopes, like an altar top, looks down at it and clicks it.
    for (size_t faceId = 0; faceId < pIndoor->faces.size(); faceId++) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId != eventId || face.facePlane.normal.z <= 0.1f)
            continue;
        const Vec3f center = face.boundingBox.center();
        for (Vec3f direction : {Vec3f(0, -1, 0), Vec3f(-1, 0, 0), Vec3f(0, 1, 0), Vec3f(1, 0, 0)}) {
            Vec3f position = center + 150 * direction;
            int sectorId = 0;
            position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
            if (position.z <= -29000)
                continue;
            const int yaw = std::lround(std::atan2(-direction.y, -direction.x) * 180 / std::numbers::pi);
            const int pitch = std::lround(std::atan2(center.z - position.z - pParty->eyeLevel, 150) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, position, yaw, pitch);
            game.tick();
            try {
                game.pointMouseAtFace(faceId);
            } catch (const Exception &) {
                continue; // The face is off screen from here.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return true;
        }
    }
    return false;
}

void useMM6SideQuestIndoorEvent(EngineController &game, int eventId) {
    const bool plate = std::ranges::any_of(pIndoor->faces, [eventId](const BLVFace &face) {
        return face.eventId == eventId && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f;
    });
    const bool wall = std::ranges::any_of(pIndoor->faces, [eventId](const BLVFace &face) {
        return face.eventId == eventId && std::abs(face.facePlane.normal.z) <= 0.1f;
    });
    if (plate) {
        auto face = std::ranges::find_if(pIndoor->faces, [eventId](const BLVFace &face) {
            return face.eventId == eventId && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f;
        });
        walkOntoPlate(game, *face, [](Vec3f position) {
                          int sectorId = 0;
                          return GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
                      },
                      [eventId] { return pParty->floor_face_id >= 0 && pIndoor->faces[pParty->floor_face_id].eventId == eventId; });
    } else if (wall) {
        useMM6CampaignChainIndoorEventFace(game, eventId);
    } else if (!clickIndoorEventFloor(game, eventId)) {
        auto decoration = std::ranges::find(pLevelDecorations, static_cast<uint16_t>(eventId), &LevelDecoration::uEventID);
        ASSERT_NE(decoration, pLevelDecorations.end()) << "Nothing of event " << eventId << " to use";
        ASSERT_TRUE(useIndoorDecoration(game, decoration - pLevelDecorations.begin())) << "Decoration of event " << eventId << " out of reach";
    }
}

void walkThroughMM6SideQuestIndoorDoor(EngineController &game, int doorEvent, int plateEvent) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    auto plate = std::ranges::find_if(pIndoor->faces, [plateEvent](const BLVFace &face) {
        return face.eventId == plateEvent && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f;
    });
    ASSERT_NE(plate, pIndoor->faces.end());
    const Vec3f plateCenter = plate->boundingBox.center();
    const BLVFace *door = nullptr;
    for (const BLVFace &face : pIndoor->faces) {
        if (face.eventId != doorEvent || std::abs(face.facePlane.normal.z) > 0.1f || face.sectorId == plate->sectorId)
            continue;
        if (!door || (face.boundingBox.center() - plateCenter).length() < (door->boundingBox.center() - plateCenter).length())
            door = &face;
    }
    ASSERT_NE(door, nullptr);
    Vec3f position = door->boundingBox.center() + 150 * door->facePlane.normal;
    int sectorId = 0;
    position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
    ASSERT_EQ(sectorId, door->sectorId);
    const int yaw = std::lround(std::atan2(-door->facePlane.normal.y, -door->facePlane.normal.x) * 180 / std::numbers::pi);
    game.teleportTo(engine->_currentLoadedMapId, position, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 100 && mm6SideQuestIndoorFloorEvent() != plateEvent; frame++)
        game.tick(); // The door slides open, then the party walks through it.
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_EQ(mm6SideQuestIndoorFloorEvent(), plateEvent);
}

int mm6SideQuestIndoorFloorEvent() {
    if (uCurrentlyLoadedLevelType != LEVEL_INDOOR || pParty->floor_face_id < 0 || pParty->floor_face_id >= std::ssize(pIndoor->faces))
        return 0;
    return pIndoor->faces[pParty->floor_face_id].eventId;
}

static int dayOfYear() {
    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
    return (time.month - 1) * 28 + time.day;
}

void restMM6SideQuestPartyUntilDay(EngineController &game, int day) {
    pParty->SetFood(1000);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-10346, -9472, 161), 180); // By the stable.
    for (int rest = 0; rest < 300 && dayOfYear() < day; rest++) {
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        game.pressGuiButton("Rest_RestAndHeal");
        game.tick();
        while (current_screen_type == SCREEN_REST)
            game.tick(); // The party rests eight hours, and the rest screen closes.
        closeMM6SideQuestDialogue(game);
    }
    ASSERT_GE(dayOfYear(), day);
}

void putMM6SideQuestItemInBackpack(ItemId itemId) {
    Item item;
    item.itemId = itemId;
    ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(item));
}

std::vector<int> mm6SideQuestBits(std::initializer_list<int> ids) {
    std::vector<int> result;
    for (int id : ids)
        if (pParty->_questBits[static_cast<QuestBit>(id)])
            result.push_back(id);
    return result;
}

std::vector<int> mm6SideQuestAwardHolders(int award) {
    std::vector<int> result;
    for (int i = 0; i < 4; i++)
        if (pParty->pCharacters[i]._achievedAwardsBits[static_cast<AwardId>(award)])
            result.push_back(i);
    return result;
}

std::vector<unsigned> mm6SideQuestTopics(int npcId) {
    const NPCData &npc = pNPCStats->pNPCData[npcId];
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id};
}

bool isMM6SideQuestNpcHired(int npcId) {
    return mm6::isEventNpcHired(*pNPCStats, npcId);
}
