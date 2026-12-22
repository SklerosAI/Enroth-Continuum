#pragma once

#include <cstdio>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8JourneyTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/MM8/MM8Seer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/mm7_data.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIHouses.h"

namespace seer_test {

inline constexpr int seer = 502; // The Seer's npcdata row.
inline constexpr HouseId seerHouse = static_cast<HouseId>(187);
inline constexpr HouseId weaponShop = static_cast<HouseId>(1); // Dagger Wound's.
inline constexpr ItemId artifact = static_cast<ItemId>(500); // A sword, so a weapon shop buys it.

inline std::string refused() {
    return pNPCTopics[mm8::seerRules().refusedText].pText;
}

inline std::string recovered() {
    return pNPCTopics[mm8::seerRules().recoveredText].pText;
}

inline int droppedCopies(ItemId item) {
    return static_cast<int>(std::ranges::count_if(pSpriteObjects, [item](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.containing_item.itemId == item;
    }));
}

inline int restingCopies(ItemId item) {
    return static_cast<int>(std::ranges::count_if(pSpriteObjects, [item](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.containing_item.itemId == item && sprite.vVelocity == Vec3f();
    }));
}

inline int carriedCopies(ItemId item) {
    return static_cast<int>(std::ranges::count_if(pParty->pCharacters.roster(), [item](const Character &member) {
        return static_cast<bool>(member.inventory.find(item));
    })) + (pParty->pPickedItem.itemId == item);
}

inline InventoryEntry giveArtifact() {
    // Puts an artifact a loot roll made into the hero's backpack.
    pParty->mm8GeneratedArtifacts[mm8::artifactCollectionIndex(artifact)] = true;
    return mm8::addItemById(&pParty->pCharacters[0].inventory, artifact, std::to_underlying(ITEM_IDENTIFIED));
}

inline void pickUp(EngineController &game, ItemId item) {
    game.goToGame();
    if (pParty->pPickedItem.itemId == item)
        return;
    const auto entry = pParty->pCharacters[0].inventory.find(item);
    ASSERT_TRUE(entry);
    const Pointi cell = mapFromInventoryGrid(entry.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline constexpr Pointi sky = {320, 40}; // High in the view, above the horizon.

inline void throwHeld(EngineController &game, Pointi point = sky) {
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseButton(BUTTON_LEFT, point); // A click on nothing throws the held item.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

inline void throwHeldIntoTheSea(EngineController &game) {
    // Wades into open sea on the loaded outdoor map and throws the held item into it.
    const ItemId item = pParty->pPickedItem.itemId;
    ASSERT_NE(item, ITEM_NULL);
    constexpr int reach = 3; // Water cells on every side of the party.
    for (int y = reach; y < 128 - reach; ++y) {
        for (int x = reach; x < 128 - reach; ++x) {
            bool open = true;
            for (int dy = -reach; dy <= reach && open; ++dy)
                for (int dx = -reach; dx <= reach && open; ++dx)
                    open = pOutdoor->pTerrain.isWaterByGrid(Pointi(x + dx, y + dy));
            if (!open)
                continue;
            const Vec2i corner = gridToWorld(Pointi(x, y));
            const Vec3f pos(corner.x + 256, corner.y - 256, 0);
            game.teleportTo(engine->_currentLoadedMapId, Vec3f(pos.x, pos.y, pOutdoor->pTerrain.heightByPos(pos)), 0);
            ASSERT_NO_FATAL_FAILURE(throwHeld(game));
            for (int frame = 0; frame < 50 && droppedCopies(item); ++frame)
                game.tick(); // The item flies and splashes down.
            ASSERT_EQ(droppedCopies(item), 0);
            return;
        }
    }
    throw Exception("No open sea on {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

inline void throwHeldOntoOpenGround(EngineController &game) {
    // Stands on flat dry ground of the loaded outdoor map with nothing the pointer could pick nearby, looks down at the
    // grass in front and throws the held item onto it.
    const ItemId item = pParty->pPickedItem.itemId;
    ASSERT_NE(item, ITEM_NULL);
    constexpr int flat = 1; // Cells of level ground on every side of the party.
    constexpr int dry = 2; // Cells without water or shore on every side, farther than the item bounces.
    constexpr float clearance = 640; // Farther than the ground the party looks at.
    const auto clear = [](const Vec3f &pos) {
        const auto near = [&pos](const Vec3f &other) { return (other.xy() - pos.xy()).length() < clearance; };
        return std::ranges::none_of(pOutdoor->pBModels, [&pos](const BSPModel &model) {
            const BBoxi &box = model.boundingBox;
            const float dx = std::max({static_cast<float>(box.x1) - pos.x, 0.0f, pos.x - static_cast<float>(box.x2)});
            const float dy = std::max({static_cast<float>(box.y1) - pos.y, 0.0f, pos.y - static_cast<float>(box.y2)});
            return Vec2f(dx, dy).length() < clearance;
        }) && std::ranges::none_of(pLevelDecorations, [&](const LevelDecoration &decoration) { return near(decoration.vPosition); }) &&
            std::ranges::none_of(pActors, [&](const Actor &actor) { return actor.aiState != Removed && near(actor.pos); }) &&
            std::ranges::none_of(pSpriteObjects, [&](const SpriteObject &sprite) { return sprite.uObjectDescID && near(sprite.vPosition); });
    };
    const Pointi ground = pViewport.center();
    game.moveMouse(ground);
    for (int y = dry; y < 127 - dry; ++y) {
        for (int x = dry; x < 127 - dry; ++x) {
            const float height = pOutdoor->pTerrain.heightByGrid(Pointi(x, y));
            bool open = true;
            for (int dy = -flat; dy <= flat + 1 && open; ++dy)
                for (int dx = -flat; dx <= flat + 1 && open; ++dx)
                    open = std::abs(pOutdoor->pTerrain.heightByGrid(Pointi(x + dx, y + dy)) - height) <= 64;
            for (int dy = -dry; dy <= dry && open; ++dy)
                for (int dx = -dry; dx <= dry && open; ++dx)
                    open = !pOutdoor->pTerrain.isWaterOrShoreByGrid(Pointi(x + dx, y + dy));
            const Vec2i corner = gridToWorld(Pointi(x, y));
            Vec3f pos(corner.x + 256, corner.y - 256, 0);
            pos.z = pOutdoor->pTerrain.heightByPos(pos);
            if (std::abs(pos.x) > maxPartyAxisDistance || std::abs(pos.y) > maxPartyAxisDistance)
                continue; // Past the map edge the party is pushed back to it or offered travel.
            if (!open || !clear(pos))
                continue;
            game.teleportTo(engine->_currentLoadedMapId, pos, 0, -20);
            if (engine->PickMouseForTargeting().pid)
                continue;
            ASSERT_NO_FATAL_FAILURE(throwHeld(game, ground));
            for (int frame = 0; frame < 300; ++frame) {
                game.tick();
                for (const SpriteObject &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.containing_item.itemId == item)
                        printf("PROBE throw frame %d pos %.2f %.2f %.2f vel %.4f %.4f %.4f ground %.2f party %.0f %.0f\n", frame, sprite.vPosition.x, sprite.vPosition.y,
                               sprite.vPosition.z, sprite.vVelocity.x, sprite.vVelocity.y, sprite.vVelocity.z, pOutdoor->pTerrain.heightByPos(sprite.vPosition), pos.x, pos.y);
            }
            fflush(stdout);
            ASSERT_EQ(droppedCopies(item), 1);
            ASSERT_EQ(restingCopies(item), 1);
            return;
        }
    }
    throw Exception("No open ground on {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

inline void enterHouse(EngineController &game, std::string_view map, HouseId house) {
    // Walks into an outdoor house, parking the map the party leaves as every real map change does.
    game.goToGame();
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(map))
        autoSave(); // teleportTo changes maps without parking the map the party leaves.
    pack_test::enterOutdoorHouse(game, map, house);
}

inline void visitSeer(EngineController &game) {
    enterHouse(game, "out02.odm", seerHouse);
    journey_test::resident(game, seer);
}

inline void askSeer(EngineController &game) {
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
}

inline void sellArtifact(EngineController &game) {
    // Sells the hero's artifact to Dagger Wound's weapon shop through the shop's sell screen.
    const auto entry = pParty->pCharacters[0].inventory.find(artifact);
    ASSERT_TRUE(entry);
    const Pointi cell = entry.geometry().topLeft();
    const Pointi pixel(6 + cell.x * 32 + 16, 32 + cell.y * 32 + 16);
    enterHouse(game, "out01.odm", weaponShop);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
    game.pressGuiButton("HouseDialogue_Option2"); // Equipment services.
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0"); // Sell.
    game.tick();
    game.moveMouse(pixel);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pixel);
    game.tick();
    ASSERT_FALSE(pParty->pCharacters[0].inventory.find(artifact));
    game.goToGame();
}

} // namespace seer_test
