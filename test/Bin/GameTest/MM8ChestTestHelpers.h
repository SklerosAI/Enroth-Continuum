#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "MM8ProfileTestHelpers.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"

#include "Utility/Exception.h"

inline constexpr int kTempleChest = 4; // Trapped, and the temple's lock is 1.

inline void clickChestCell(EngineController &game, int chestId, Pointi cell) {
    game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[chestId].chestTypeId].inventoryOffset + cell * 32 + Pointi(16, 16));
    game.tick();
}

inline int chestWindow() {
    return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1;
}

inline int trapSprites() {
    return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID && object.spriteId >= SPRITE_TRAP_FIRE && object.spriteId <= SPRITE_TRAP_BODY;
    });
}

inline void standAtEventFace(EngineController &game, int eventId) {
    // Stands the party in front of a side face that runs the event, facing it.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const std::vector<BLVFace> &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != eventId || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue; // The chest stands against a wall on this side.
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        return;
    }
    throw Exception("No face to stand in front of runs event {}", eventId);
}

inline void pressSpace(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

inline void travel(EngineController &game, int eventId) {
    // Uses the map exit that runs the event and confirms the trip.
    standAtEventFace(game, eventId);
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    game.skipLoadingScreen();
    game.tick();
    if (current_screen_type == SCREEN_NPC_DIALOGUE) { // The Abandoned Temple's priest greets the party.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
}

inline void enterAbandonedTemple(EngineController &game) {
    createClassProfileHero(game);
    travel(game, 501); // The temple entrance on Dagger Wound Island.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    standAtEventFace(game, 85); // Chest 4's event.
}
