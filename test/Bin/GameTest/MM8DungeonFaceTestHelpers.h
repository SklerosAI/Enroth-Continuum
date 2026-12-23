#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>
#include <vector>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "Testing/Game/CommonTapeRecorder.h"
#include "Testing/Game/TestController.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UITransition.h"
#include "Io/Mouse.h"
#include "Library/Color/ColorTable.h"
#include "Utility/Exception.h"

enum class DungeonRoute {
    DUNGEON_ROUTE_DIALOG,
    DUNGEON_ROUTE_IMMEDIATE,
};
using enum DungeonRoute;

struct DungeonFaceInput {
    // Placement, camera and input that reached an original event face.
    MapId map = MAP_INVALID;
    int face = -1;
    Vec3f stand;
    int yaw = 0;
    int pitch = 0;
    std::optional<Pointi> click; // Mouse position of the click, nullopt when Space reached the face.
};

inline bool offersDungeonDialog(int event) {
    auto *window = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
    return current_screen_type == SCREEN_INPUT_BLV && window && window->continuation().context.eventId == event;
}

inline bool leavesMap(MapId source) {
    return engine->_currentLoadedMapId != source || uGameState == GAME_STATE_CHANGE_LOCATION || pGameLoadingUI_ProgressBar->IsActive();
}

/**
 * @param stand                         Where a test is about to place the party on the current indoor map.
 * @return                              Whether the party's floor query finds a floor there. A party placed where it
 *                                      doesn't hits the "level built with errors" assert in `BLV_ProcessPartyActions`.
 */
inline bool hasIndoorFloor(const Vec3f &stand) {
    const Vec3f probe = stand + Vec3f(0, 0, pParty->radius);
    int sector = 0;
    int face = -1;
    float floor = GetIndoorFloorZ(probe, &sector, &face);
    if (floor == -30000 || face == -1)
        floor = GetApproximateIndoorFloorZ(probe, &sector, &face);
    return floor != -30000 && face != -1;
}

/**
 * Places the party in front of a clickable face of an event and presses Space, then clicks the face, until the game
 * does what the caller expects. Placement and camera are fixtures, the input is what a player would do.
 *
 * @param game                          Game controller.
 * @param event                         Event of the face, on the current map.
 * @param accepted                      Whether the input did what it should, checked after each Space and each click.
 * @return                              Placement, camera and input that worked.
 * @throws Exception                    If no face of the event accepted any input.
 */
inline DungeonFaceInput useEventFace(EngineController &game, int event, const std::function<bool()> &accepted) {
    const MapId source = engine->_currentLoadedMapId;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (size_t i = 0; i < faces.size(); ++i) {
        const auto face = faces[i];
        if (face.eventId != event || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        const Vec3f center = face.boundingBox.center();
        const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
        float doorFloor = center.z;
        for (int vertex : face.vertexIds)
            doorFloor = std::min(doorFloor, vertices[vertex].z); // Bounds include a below-floor margin.
        std::vector<Vec2f> approaches;
        if (face.facePlane.normal.xy().length() >= 0.5f) {
            const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
            approaches = {normal, -normal};
        } else {
            approaches = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; // Native clickable stair/floor entrances.
        }
        std::vector<Vec3f> anchors = {center};
        for (int vertex : face.vertexIds) {
            const auto &point = vertices[vertex];
            const Vec3f anchor(0.05f * center.x + 0.95f * point.x, 0.05f * center.y + 0.95f * point.y, center.z);
            if (std::ranges::find(anchors, anchor) == anchors.end())
                anchors.push_back(anchor); // A panel's center can sit beside a narrow approach floor.
        }
        for (const auto &anchor : anchors) {
            for (const auto &approach : approaches) {
                for (int distance : {180, 80, 32, 320, 480}) {
                    Vec3f stand(anchor.x + approach.x * distance, anchor.y + approach.y * distance, doorFloor + 1);
                    if (indoor && (!pIndoor->GetSector(stand) || !hasIndoorFloor(stand)))
                        continue;
                    const Vec2f delta = center.xy() - stand.xy();
                    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                    const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                        180 / std::numbers::pi), -40, 40);
                    for (int pitch : {aim, 0, -20, 20}) {
                        DungeonFaceInput input = {source, static_cast<int>(i), stand, yaw, pitch, std::nullopt};
                        pParty->velocity = Vec3f(); // Clear the placement fixture before teleportTo advances physics.
                        game.teleportTo(source, stand, yaw, pitch);
                        pParty->velocity = Vec3f();
                        game.tick();
                        if ((pParty->pos.xy() - stand.xy()).length() > 96)
                            continue; // A native touch event can move this placement before the interaction.
                        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                        game.tick();
                        if (accepted())
                            return input;
                        game.goToGame();
                        try {
                            game.pointMouseAtFace(i);
                            input.click = mouse->position();
                            game.pressAndReleaseButton(BUTTON_LEFT);
                            game.tick();
                        } catch (const Exception &) {
                            // Another bounded side/pitch can reach the actual face, never a replacement event.
                        }
                        if (accepted())
                            return input;
                        game.goToGame();
                    }
                }
            }
        }
    }
    throw Exception("No native face accepted input on {} event {}", pMapTable->pInfos[source].fileName, event);
}

/** Placement/camera are fixtures. Space or a picked mouse click must reach the original clickable face. */
inline DungeonFaceInput useDungeonFace(EngineController &game, int event, DungeonRoute route = DUNGEON_ROUTE_DIALOG) {
    const MapId source = engine->_currentLoadedMapId;
    return useEventFace(game, event, [=] {
        return route == DUNGEON_ROUTE_DIALOG ? offersDungeonDialog(event) : leavesMap(source);
    });
}

inline void repeatDungeonFaceInput(EngineController &game, const DungeonFaceInput &input) {
    // Repeats an input found by useEventFace, whether or not the face accepts it now.
    if (engine->_currentLoadedMapId != input.map)
        throw Exception("A face input from {} can't be repeated on {}", pMapTable->pInfos[input.map].fileName,
            pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    pParty->velocity = Vec3f();
    game.teleportTo(input.map, input.stand, input.yaw, input.pitch);
    pParty->velocity = Vec3f();
    game.tick();
    if (input.click) {
        game.moveMouse(*input.click);
        game.tick(); // The pick sees the new position only once the queued move is processed.
        game.pressAndReleaseButton(BUTTON_LEFT, *input.click);
    } else {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    }
    game.tick();
}

inline void finishDungeonTransition(EngineController &game, MapId target) {
    for (int frame = 0; frame < 120; ++frame) {
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame(); // Dismiss only the original destination's greeting.
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
    }
    throw Exception("Dungeon transition did not settle at {}", pMapTable->pInfos[target].fileName);
}

inline constexpr Vec2f islandStart = {3560, 7696}; // Where a new party starts on the island.
inline constexpr std::array<Vec2f, 7> templeWalk = {{
    {-3008, -1536}, {-2800, -1536}, {-2800, -1088}, {-3264, -1088}, {-3264, -1536}, {-2800, -1536}, {-2800, -224},
}}; // Down the temple's entrance tower, landing by landing, as the dungeon journey walks it.

inline void walkThroughTempleDoor(EngineController &game, MapId target) {
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, target);
}

inline bool isMapBookWall(const DrawnSegment &segment) {
    return segment.color == colorTable.Black; // The map book draws walls black and decorations white.
}

inline AccessibleVector<DrawnSegment> mapBookWalls(EngineController &game, TestController &test, const TestMultiTape<DrawnSegment> &segments) {
    // Opens the map book with its key, tapes the walls on its widest page into segments and closes it again.
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MAPS_BOOK);
    ASSERT_EQ(viewparams->uMapBookMapZoom, 384u);
    test.startTaping();
    game.tick();
    test.stopTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NE(segments.size(), 0u);
    return segments.back().filter(isMapBookWall); // A frame equal to the last taped one adds no entry.
}

inline bool drawsAll(const AccessibleVector<DrawnSegment> &walls, const AccessibleVector<DrawnSegment> &others) {
    return std::ranges::all_of(others, [&](const DrawnSegment &wall) { return walls.contains(wall); });
}
