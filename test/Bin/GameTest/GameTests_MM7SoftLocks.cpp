#include <limits>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "MM8ChestTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

static constexpr int kSeashellChest = 2; // Emerald Isle's chest that ships with a Seashell among its random items.
static constexpr int kSeashellChestEvent = 119;

static void packChestPastItsQuestItem(int chestId, ItemId questItem, ItemId filler = ITEM_GEM_RUBY, ItemId extra = ITEM_NULL) {
    ChestInventory &inventory = vChests[chestId].inventory;
    ASSERT_FALSE(vChests[chestId].Initialized());
    ASSERT_TRUE(inventory.find(questItem));
    ASSERT_EQ(Item(filler).inventorySize(), Sizei(1, 1));
    const Item quest = *inventory.find(questItem);
    const Sizei grid = inventory.gridSize();
    inventory.clear();
    for (int cell = 0; cell < grid.w * grid.h; cell++)
        ASSERT_TRUE(inventory.stash(Item(filler)));
    if (extra != ITEM_NULL)
        ASSERT_TRUE(inventory.stash(Item(extra)));
    ASSERT_TRUE(inventory.stash(quest));
}

static std::pair<int, int> gridCellOf(int chestId, ItemId id) {
    // The item's top-left grid cell, or -1, -1 while it is unplaced or gone.
    InventoryEntry entry = vChests[chestId].inventory.find(id);
    if (!entry || entry.zone() != INVENTORY_ZONE_GRID)
        return {-1, -1};
    return {entry.geometry().x, entry.geometry().y};
}

static Vec3f nearestShoreWater() {
    // Center of the water tile nearest to the party that has land on the next two tiles to the north.
    Vec3f result;
    float bestDistance = std::numeric_limits<float>::max();
    for (int y = 2; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            if (!pOutdoor->pTerrain.isWaterByGrid({x, y}) || pOutdoor->pTerrain.isWaterByGrid({x, y - 1}) ||
                pOutdoor->pTerrain.isWaterByGrid({x, y - 2}))
                continue;
            const Vec3f center((x - 64) * 512 + 256, (63 - y) * 512 + 256, 0);
            const float distance = (center - pParty->pos).xy().length();
            if (distance < bestDistance) {
                bestDistance = distance;
                result = center;
            }
        }
    }
    result.z = pOutdoor->pTerrain.heightByPos(result);
    return result;
}

static void killByInput(EngineController &game, int actorId) {
    // The party swings at the monster until it falls, and follows it when it gets out of reach.
    for (int attack = 0; attack < 300 && !pActors[actorId].IsNotAlive(); attack++) {
        Vec3f toActor = pActors[actorId].pos - pParty->pos;
        toActor.z = 0;
        if (toActor.length() > 380) {
            const int yawDegrees = TrigLUT.atan2(toActor.x, toActor.y) * 90 / 512;
            toActor.normalize();
            game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos - toActor * 300, yawDegrees);
        }
        game.pointMouseAtActor(actorId);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actorId].aiState != Dead; frame++) // The monster falls.
        game.tick();
}

GAME_TEST(MM7SoftLocks, ChestLaysOutItsQuestItemFirst) {
    // A quest item listed after enough items to fill a chest's grid was left off the grid, so a chest could hide the item
    // a quest needs. Emerald Isle's chest is packed with Rubies ahead of its Seashell. In every chest_try_place_items
    // mode the Seashell is on the grid when the chest first opens and the party takes it from there.
    for (int mode : {0, 1, 2}) {
        SCOPED_TRACE(mode);
        test.prepareForNextTest();
        engine->config->gameplay.ChestTryPlaceItems.setValue(mode);
        game.startNewGame();
        ASSERT_NO_FATAL_FAILURE(packChestPastItsQuestItem(kSeashellChest, ITEM_QUEST_SEASHELL));
        const std::string shellIcon = pItemTable->items[ITEM_QUEST_SEASHELL].iconName;
        auto cellTape = tapes.custom([] { return gridCellOf(kSeashellChest, ITEM_QUEST_SEASHELL); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto quadsTape = tapes.hudQuads();
        auto screenTape = tapes.screen();
        test.startTaping();

        standAtEventFace(game, kSeashellChestEvent);
        pressSpace(game);
        const auto chestScreen = quadsTape.back();
        const std::pair<int, int> cell = cellTape.back();
        ASSERT_NE(cell, std::pair(-1, -1));
        const Pointi offset = chestTable[vChests[kSeashellChest].chestTypeId].inventoryOffset;
        game.pressAndReleaseButton(BUTTON_LEFT, offset + Pointi(cell.first, cell.second) * 32 + Pointi(16, 16));
        game.tick();

        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST));
        EXPECT_TRUE(chestScreen.contains([&](const DrawnQuad &quad) { return quad.texture == shellIcon; }));
        EXPECT_EQ(cellTape, tape(std::pair(-1, -1), cell, std::pair(-1, -1)));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, ITEM_QUEST_SEASHELL));
    }
}

GAME_TEST(MM7B80, CrowdedChestKeepsSlotOrderAfterItsQuestItem) {
    // The Seashell should fit ahead of common loot and the last, more valuable gem should stay buried.
    game.startNewGame();
    auto &option = engine->config->gameplay.FixChestPacking;
    const bool previous = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous));
    option.setValue(true);
    ASSERT_LT(Item(ITEM_GEM_BLUE_QUARTZ).GetValue(), Item(ITEM_GEM_RUBY).GetValue());
    ASSERT_EQ(Item(ITEM_GEM_RUBY).inventorySize(), Sizei(1, 1));
    ASSERT_NO_FATAL_FAILURE(packChestPastItsQuestItem(kSeashellChest, ITEM_QUEST_SEASHELL, ITEM_GEM_BLUE_QUARTZ, ITEM_GEM_RUBY));
    standAtEventFace(game, kSeashellChestEvent);

    auto screen = tapes.screen();
    auto shell = tapes.custom([] { return gridCellOf(kSeashellChest, ITEM_QUEST_SEASHELL); });
    auto ruby = tapes.custom([] { return gridCellOf(kSeashellChest, ITEM_GEM_RUBY); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    pressSpace(game);
    ASSERT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHEST));
    const auto [x, y] = shell.back();
    ASSERT_NE(shell.back(), std::pair(-1, -1));
    EXPECT_EQ(ruby, tape(std::pair(-1, -1)));
    const Pointi offset = chestTable[vChests[kSeashellChest].chestTypeId].inventoryOffset;
    game.pressAndReleaseButton(BUTTON_LEFT, offset + Pointi(x, y) * 32 + Pointi(16, 16));
    game.tick();
    EXPECT_EQ(held, tape(ITEM_NULL, ITEM_QUEST_SEASHELL));
    EXPECT_EQ(shell, tape(std::pair(-1, -1), std::pair(x, y), std::pair(-1, -1)));
}

GAME_TEST(MM7SoftLocks, CorpseOnWaterKeepsItsItem) {
    // A monster that died on water vanished with the item it carried, so a quest item it held was lost for good. Its
    // corpse stays on the water until the party loots it.
    game.startNewGame();
    const Vec3f water = nearestShoreWater();
    game.teleportTo(engine->_currentLoadedMapId, water + Vec3f(0, 1024, 0), 270); // Two tiles inland, facing the water.
    Actor *carrier = game.spawnMonster(water, MONSTER_RAT_A, SPAWN_DUMMY);
    carrier->carriedItemId = ITEM_QUEST_SEASHELL;
    const int id = carrier->id;
    auto stateTape = actorTapes.aiState(id);
    auto shellTape = tapes.totalItemCount(ITEM_QUEST_SEASHELL);
    test.startTaping();

    killByInput(game, id);
    game.tick(); // A frame passes with the corpse on the water.
    Vec3f toCorpse = pActors[id].pos - pParty->pos;
    toCorpse.z = 0;
    const int yawDegrees = TrigLUT.atan2(toCorpse.x, toCorpse.y) * 90 / 512;
    toCorpse.normalize();
    game.teleportTo(engine->_currentLoadedMapId, pActors[id].pos - toCorpse * 300, yawDegrees); // The corpse drifted out of reach.
    game.pointMouseAtActor(id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(stateTape, Dead);
    EXPECT_EQ(stateTape.back(), Removed);
    EXPECT_EQ(shellTape, tape(0, 1));
}
