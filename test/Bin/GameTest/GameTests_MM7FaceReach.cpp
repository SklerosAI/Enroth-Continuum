#include <algorithm>
#include <cstdio>
#include <vector>
#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"

#include "Utility/Math/TrigLut.h"

constexpr int kDuneChestFront = 3153; // The front of chest 4 in Bracada Desert, south of a sand dune.
constexpr int kDuneChestLid = 3151; // The south side of the same chest's lid.

static void pointMouseAtHiddenFace(EngineController &game, int faceId) {
    // Moves the mouse to where the middle of an outdoor face would show if nothing stood in front of it.
    const Vec3f center = pOutdoor->faces[faceId].boundingBox.center();
    game.moveMouse(pCamera3D->Project(pCamera3D->ViewTransform(&center)).toInt());
    game.tick();
}

GAME_TEST(MM7FaceReach, DuneBetweenThePartyAndAChestBlocksSpaceAndClick) {
    // Space and a click opened a Bracada Desert chest through the sand dune in front of it.
    auto screenTape = tapes.screen();
    auto chestTape = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });

    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98); // South of the chest, with nothing in between.
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.goToGame();
    game.pointMouseAtFace(kDuneChestLid);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // The click reaches the world on the frame after it.
    game.goToGame();

    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22576, 15536, 0), 220); // North of the dune, facing the chest.
    pointMouseAtHiddenFace(game, kDuneChestFront);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_EQ(chestTape, tape(-1, 4, -1, 4, -1));
}

static bool probeTerrainBetween(const Vec3f &origin, const Vec3f &target) {
    const Vec3f segment = target - origin;
    const float length = segment.length();
    for (float distance = 16; distance < length - 16; distance += 16) {
        const Vec3f point = origin + segment * (distance / length);
        if (pOutdoor->pTerrain.heightByPos(point) > point.z)
            return true;
    }
    return false;
}

static bool probeFaceHidden(int faceId, const Vec3f &camera) {
    const BLVFace &face = pOutdoor->faces[faceId];
    Vec3f center;
    for (int v : face.vertexIds)
        center += pOutdoor->vertices[v];
    center /= static_cast<float>(face.vertexIds.size());
    if (!probeTerrainBetween(camera, center))
        return false;
    for (int v : face.vertexIds)
        if (!probeTerrainBetween(camera, pOutdoor->vertices[v] + (center - pOutdoor->vertices[v]) * 0.1f))
            return false;
    return true;
}

GAME_TEST(MM7FaceReach, ProbeDuneScan) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98);
    game.tick();
    printf("PROBE scan camera %.0f %.0f %.0f party %.0f %.0f %.0f\n", pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z,
           pParty->pos.x, pParty->pos.y, pParty->pos.z);
    const int event = pOutdoor->faces[kDuneChestFront].eventId;
    std::vector<int> faces;
    for (size_t i = 0; i < pOutdoor->faces.size(); i++)
        if (pOutdoor->faces[i].eventId == event)
            faces.push_back(static_cast<int>(i));
    printf("PROBE scan event %d faces", event);
    for (int f : faces)
        printf(" %d(%.2f,%.2f,%.2f)", f, pOutdoor->faces[f].facePlane.normal.x, pOutdoor->faces[f].facePlane.normal.y, pOutdoor->faces[f].facePlane.normal.z);
    printf("\n");
    const Vec3f chest = pOutdoor->faces[kDuneChestFront].boundingBox.center();
    struct Hit { float distance; Vec3f pos; };
    std::vector<Hit> hits;
    for (float y = chest.y - 520; y <= chest.y + 520; y += 16) {
        for (float x = chest.x - 520; x <= 22500; x += 16) {
            const float ground = pOutdoor->pTerrain.heightByPos(Vec3f(x, y, 0));
            const Vec3f camera(x, y, ground + pParty->eyeLevel);
            float nearest = 1e9f;
            bool allHidden = true;
            for (int f : faces) {
                nearest = std::min(nearest, (pOutdoor->faces[f].boundingBox.center() - camera).length());
                if (!probeFaceHidden(f, camera)) {
                    allHidden = false;
                    break;
                }
            }
            if (allHidden && nearest < 470)
                hits.push_back({nearest, Vec3f(x, y, ground)});
        }
    }
    std::ranges::sort(hits, {}, &Hit::distance);
    printf("PROBE scan hits %zu\n", hits.size());
    for (size_t i = 0; i < hits.size() && i < 25; i++)
        printf("PROBE scan hit %.0f at %.0f %.0f %.0f\n", hits[i].distance, hits[i].pos.x, hits[i].pos.y, hits[i].pos.z);
    for (size_t i = 0; i < hits.size() && i < 4; i++) {
        const Vec3f pos = hits[i * hits.size() / 4].pos;
        const Vec2f delta = chest.xy() - pos.xy();
        game.teleportTo(MAP_BRACADA_DESERT, pos, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
        game.tick();
        bool hidden = true;
        for (int f : faces)
            hidden = hidden && probeFaceHidden(f, Vec3f(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z));
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        const int afterSpace = static_cast<int>(current_screen_type);
        game.goToGame();
        pointMouseAtHiddenFace(game, kDuneChestFront);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        printf("PROBE scan try %.0f %.0f %.0f yaw %d camera %.0f %.0f %.0f hidden-live %d space %d click %d\n", pos.x, pos.y, pos.z,
               static_cast<int>(TrigLUT.atan2(delta.x, delta.y) * 90 / 512), pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y,
               pCamera3D->vCameraPos.z, hidden, afterSpace, static_cast<int>(current_screen_type));
        game.goToGame();
    }
    fflush(stdout);
}
