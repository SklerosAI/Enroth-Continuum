#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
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
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/MM8ChestLayout.h"

#include "Utility/Exception.h"

inline constexpr int kTempleChest = 4; // Trapped, and the temple's lock is 1.

inline void clickChestCell(EngineController &game, int chestId, Pointi cell) {
    const Pointi native = chestTable[vChests[chestId].chestTypeId].inventoryOffset + cell * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, mm8ChestScreenPoint(native));
    game.tick();
}

inline int chestWindow() {
    return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1;
}

inline void clickChestFace(EngineController &game, int faceId, Vec3f stand) {
    const Vec3f toFace = pIndoor->faces.at(faceId).boundingBox.center() - stand;
    const float degrees = 180 / std::numbers::pi;
    const int yaw = std::lround(std::atan2(toFace.y, toFace.x) * degrees);
    const int pitch = std::clamp<int>(std::lround(std::atan2(toFace.z - pParty->eyeLevel, toFace.xy().length()) * degrees), -20, 20);
    pParty->velocity = {};
    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
    game.pointMouseAtFace(faceId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

inline constexpr Vec3f kEepChestSide(-512, -1016, -383); // Raised floor south of the Church of Eep chest.
inline constexpr int kEepChestSideFace = 312;

inline int gridItemsNeedingIdentification(int chestId, bool identified) {
    // The items on the chest's grid that need identification and are, or aren't, identified.
    return static_cast<int>(std::ranges::count_if(vChests[chestId].inventory.entries(), [=](InventoryEntry entry) {
        return entry.zone() == INVENTORY_ZONE_GRID && pItemTable->items[entry->itemId].identifyAndRepairDifficulty > 0 &&
            entry->IsIdentified() == identified;
    }));
}

inline int gridItemsNeedingIdentification(int chestId) {
    return gridItemsNeedingIdentification(chestId, false) + gridItemsNeedingIdentification(chestId, true);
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
        const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, vertices[vertex].z); // Face bounds include a below-floor margin.
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, floor + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue; // The chest stands against a wall on this side.
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        pParty->velocity = Vec3f();
        return;
    }
    throw Exception("No face to stand in front of runs event {}", eventId);
}

inline void waitForTrapEffect(EngineController &game) {
    // A live trap billboard can intercept the keyboard pick. Let its normal effect finish before retrying input.
    for (int frame = 0; frame < 256 && trapSprites(); ++frame)
        game.tick();
    ASSERT_EQ(trapSprites(), 0);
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

inline void travelToNativeMap(EngineController &game, int event, MapId destination) {
    // The genuine corpse attacks leave recovery in the saved character. Let it expire normally before requiring
    // an acting recipient for a native face interaction. Do not clear recovery or force the selected owner.
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    standAtEventFace(game, event);
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    // An immediate native exit can finish its loading surface in the input frame. Require the actual destination
    // and settled input rather than waiting for a second loading screen that may never appear.
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("Native trip to {} stayed on {} screen {} with selected {}",
        std::to_underlying(destination), std::to_underlying(engine->_currentLoadedMapId),
        std::to_underlying(current_screen_type), pParty->hasActiveCharacter());
}

inline void enterAbandonedTemple(EngineController &game) {
    createClassProfileHero(game);
    travel(game, 501); // The temple entrance on Dagger Wound Island.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    standAtEventFace(game, 85); // Chest 4's event.
}
