#include <algorithm>
#include <cmath>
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

    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22450, 15560, 244), 231); // Up the valley side north-east of the chest, the dune's toe in between.
    pointMouseAtHiddenFace(game, kDuneChestFront);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);

    EXPECT_EQ(screenTape, tape(SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_EQ(chestTape, tape(4, -1, 4, -1));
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


GAME_TEST(MM7FaceReach, ProbeDuneClickScan) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22284, 15028, 0), 98);
    game.tick();
    const int event = pOutdoor->faces[kDuneChestFront].eventId;
    std::vector<int> faces;
    for (size_t i = 0; i < pOutdoor->faces.size(); i++)
        if (pOutdoor->faces[i].eventId == event)
            faces.push_back(static_cast<int>(i));
    const Vec3f chest = pOutdoor->faces[kDuneChestFront].boundingBox.center();
    int tried = 0, opened = 0;
    for (float y = chest.y - 512; y <= chest.y + 512; y += 32) {
        for (float x = chest.x - 512; x <= 22400; x += 32) {
            const float ground = pOutdoor->pTerrain.heightByPos(Vec3f(x, y, 0));
            const Vec3f eye(x, y, ground + pParty->eyeLevel);
            if ((chest - eye).length() > 480)
                continue;
            bool hidden = true;
            for (int f : faces)
                hidden = hidden && probeFaceHidden(f, eye);
            if (!hidden)
                continue;
            const Vec2f delta = chest.xy() - eye.xy();
            const int yaw = TrigLUT.atan2(delta.x, delta.y) * 90 / 512;
            const int pitch = -static_cast<int>(std::atan2(eye.z - chest.z, delta.length()) * 180 / 3.14159265f);
            game.goToGame();
            game.teleportTo(MAP_BRACADA_DESERT, Vec3f(x, y, ground), yaw, pitch);
            game.tick();
            pointMouseAtHiddenFace(game, kDuneChestFront);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2);
            tried++;
            if (current_screen_type == SCREEN_CHEST) {
                opened++;
                printf("PROBE open at %.0f %.0f %.0f yaw %d pitch %d dist %.0f\n", x, y, ground, yaw, pitch, (chest - eye).length());
            }
        }
    }
    printf("PROBE tried %d opened %d\n", tried, opened);
    fflush(stdout);
    FAIL() << "TEMP probe";
}
