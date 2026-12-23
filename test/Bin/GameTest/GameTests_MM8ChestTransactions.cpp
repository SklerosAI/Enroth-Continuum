#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/AssetsManager.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Actor.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Random/SequentialRandomEngine.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

static constexpr ItemId kPowerStone = static_cast<ItemId>(618); // MM8's Power Stone, authored in Dagger Wound chest 0.
static constexpr ItemId kAmber = static_cast<ItemId>(180); // MM8's Amber, one inventory cell.
static constexpr ItemId kZircon = static_cast<ItemId>(177); // MM8's Zircon, an ordinary gem.
static constexpr ItemId kMediumPile = static_cast<ItemId>(188); // MM8's medium gold pile.
static constexpr int kPileChest = 14; // Ravage Roaming's chest of authored gold piles. Trapped, and the map's lock is 4.

static Item nativeChestItem(ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id);
    return item;
}

static void openDaggerWoundChest(EngineController &game) {
    // Clicks the chest next to the hero's starting point, which opens chest 0.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static Pointi firstGridCell(int chestId, bool gold) {
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->isGold() == gold)
            return entry.geometry().topLeft();
    throw Exception("Chest {} shows no {} on its grid", chestId, gold ? "gold" : "item");
}

static Pointi otherGridCell(int chestId, ItemId skip) {
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->itemId != skip)
            return entry.geometry().topLeft();
    throw Exception("Chest {} shows nothing else on its grid", chestId);
}

static int chestCount(int chestId, ItemId id) {
    return std::ranges::distance(vChests[chestId].inventory.entries(id));
}

static int packCount(ItemId id) {
    return std::ranges::distance(pParty->pCharacters[0].inventory.entries(id));
}

static int chestGold(int chestId) {
    int result = 0;
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry->isGold())
            result += entry->goldAmount;
    return result;
}

static std::vector<int> chestContents(int chestId) {
    // The chest's flags, then every item with its grid cell.
    std::vector<int> result = {std::to_underlying(vChests[chestId].flags)};
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        result.insert(result.end(), {std::to_underlying(entry->itemId), entry.geometry().x, entry.geometry().y});
    return result;
}

static std::vector<int> contentIds(const std::vector<int> &contents) {
    std::vector<int> result;
    for (size_t i = 1; i < contents.size(); i += 3)
        result.push_back(contents[i]);
    std::ranges::sort(result);
    return result;
}

static std::vector<int> packIds() {
    std::vector<int> result;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
        result.push_back(std::to_underlying(entry->itemId));
    std::ranges::sort(result);
    return result;
}

static std::vector<int> removed(const std::vector<int> &before, const std::vector<int> &after) {
    std::vector<int> result;
    std::ranges::set_difference(before, after, std::back_inserter(result));
    return result;
}

static std::pair<int, int> gridCellOf(int chestId, ItemId id) {
    // The item's top-left grid cell, or -1, -1 while it is unplaced or gone.
    InventoryEntry entry = vChests[chestId].inventory.find(id);
    if (!entry || entry.zone() != INVENTORY_ZONE_GRID)
        return {-1, -1};
    return {entry.geometry().x, entry.geometry().y};
}

static std::vector<Pointi> fittingCells(int chestId, Sizei size) {
    // Every cell, in row-major order, where an item of this size fits with its top-left corner.
    std::vector<Pointi> result;
    const Sizei grid = vChests[chestId].inventory.gridSize();
    for (int y = 0; y < grid.h; y++)
        for (int x = 0; x < grid.w; x++)
            if (vChests[chestId].inventory.canAdd(Pointi(x, y), size))
                result.push_back(Pointi(x, y));
    return result;
}

static void fillChestAroundHeldItem(int chestId) {
    // Leaves no cell for the held item but empty records among the first width x height: the chest holds one copy of
    // the hero's largest item and copies of the held item everywhere else.
    ChestInventory &inventory = vChests[chestId].inventory;
    inventory.clear();
    Item largest;
    for (auto entry : pParty->pCharacters[0].inventory.entries())
        if (entry->inventorySize().w * entry->inventorySize().h > largest.inventorySize().w * largest.inventorySize().h)
            largest = *entry;
    ASSERT_GE(largest.inventorySize().w * largest.inventorySize().h, 2);
    inventory.add(largest);
    while (inventory.tryAdd(pParty->pPickedItem)) {}
}

static GUIButton *chestPageButton() {
    if (!pGUIWindow_CurrentChest)
        return nullptr;
    const auto button = std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_NextPage", &GUIButton::id);
    return button == pGUIWindow_CurrentChest->vButtons.end() ? nullptr : *button;
}

static void packChestPast(int chestId, Item last) {
    // Before the chest is first laid out, fills it with one-cell Amber for every cell of its grid and puts the item after
    // them, so laying the chest out in record order leaves no room for it.
    ChestInventory &inventory = vChests[chestId].inventory;
    const Sizei grid = inventory.gridSize();
    ASSERT_LT(grid.w * grid.h, Inventory::MAX_ITEMS);
    ASSERT_FALSE(vChests[chestId].Initialized());
    Item amber;
    mm8::setItemIdIntoNull(&amber, kAmber);
    inventory.clear();
    for (int cell = 0; cell < grid.w * grid.h; cell++)
        inventory.stash(amber);
    inventory.stash(last);
}

static void packChestPastItsPowerStone(int chestId) {
    ASSERT_TRUE(vChests[chestId].inventory.find(kPowerStone));
    packChestPast(chestId, *vChests[chestId].inventory.find(kPowerStone));
}

static void packChestPastAZircon(int chestId) {
    // Packs the chest past a Zircon that it doesn't ship with.
    Item zircon;
    mm8::setItemIdIntoNull(&zircon, kZircon);
    packChestPast(chestId, zircon);
}

static std::vector<int> chestArtifacts() {
    // Artifacts in the map's chests, in chest and record order.
    std::vector<int> result;
    for (const Chest &chest : vChests)
        for (InventoryConstEntry entry : chest.inventory.entries())
            if (std::to_underlying(entry->itemId) >= 500 && std::to_underlying(entry->itemId) <= 542)
                result.push_back(std::to_underlying(entry->itemId));
    return result;
}

static std::vector<int> foundArtifacts() {
    std::vector<int> result;
    for (int i = 0; i < std::ssize(pParty->mm8GeneratedArtifacts); ++i)
        if (pParty->mm8GeneratedArtifacts[i])
            result.push_back(500 + i);
    return result;
}

static bool placedItemsIdentified(int chestId) {
    // Whether the chest shows items on its grid and every one of them is identified.
    bool placed = false;
    for (InventoryEntry entry : vChests[chestId].inventory.entries()) {
        if (entry.zone() != INVENTORY_ZONE_GRID)
            continue;
        if (!entry->IsIdentified())
            return false;
        placed = true;
    }
    return placed;
}

GAME_TEST(MM8ChestTransactions, AuthoredItemMovesIntoThePackOnce) {
    // The Power Stone is authored in the first Dagger Wound chest. A click lifts it onto the cursor and the hero's key
    // drops it into the pack, and on every frame it is in exactly one of the three places.
    createClassProfileHero(game);
    auto chestTape = tapes.custom([] { return chestCount(0, kPowerStone); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto packTape = tapes.custom([] { return packCount(kPowerStone); });
    auto totalTape = tapes.custom([] {
        return chestCount(0, kPowerStone) + (pParty->pPickedItem.itemId == kPowerStone) + packCount(kPowerStone);
    });
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    clickChestCell(game, 0, vChests[0].inventory.find(kPowerStone).geometry().topLeft());
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(chestTape, tape(1, 0));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone, ITEM_NULL));
    EXPECT_EQ(packTape, tape(0, 1));
    EXPECT_EQ(totalTape, tape(1));
}

GAME_TEST(MM8ChestTransactions, GoldPileGoesToTheParty) {
    // A click on a gold pile in the first Dagger Wound chest moves its whole amount to the party and puts nothing on
    // the cursor. The pile is rolled loot from the chest's random markers.
    createClassProfileHero(game);
    auto goldTape = tapes.gold();
    auto chestGoldTape = tapes.custom([] { return chestGold(0); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    clickChestCell(game, 0, firstGridCell(0, true));

    ASSERT_EQ(chestGoldTape.size(), 2);
    EXPECT_LT(chestGoldTape.delta(), 0);
    EXPECT_EQ(goldTape.size(), 2);
    EXPECT_EQ(goldTape.delta(), -chestGoldTape.delta());
    EXPECT_EQ(heldTape, tape(ITEM_NULL));
}

static void aimAtOutdoorChest(EngineController &game, int chest) {
    auto events = engine->_localEventMap.enumerateTriggers(EVENT_OpenChest);
    for (size_t i = 0; i < pOutdoor->faces.size(); ++i) {
        const BLVFace face = pOutdoor->faces[i];
        if (!face.Visible() || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(events, [face, chest](EventTrigger trigger) {
            return trigger.eventId == face.eventId &&
                engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.chest_id == chest;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pOutdoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            for (int distance : {180, 80, 320}) {
                const Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance, floor + 1);
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                try {
                    game.pointMouseAtFace(i); // The picker must verify this exact authored face before any click.
                    return;
                } catch (const Exception &) {
                    // A neighboring chest or the other side of this panel can occlude the chosen face.
                }
            }
        }
    }
    throw Exception("No visible authored face for outdoor chest {}", chest);
}

GAME_TEST(MM8ChestTransactions, AuthoredGoldPileRollsItsAmount) {
    // Gold piles authored with no amount in Ravage Roaming's chests stayed empty and gave the party no gold. Opening
    // the chest rolls the medium pile's amount and identifies it, and a click moves that amount to the party.
    createClassProfileHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out08.odm"), Vec3f(0, 0, 0), 0);
    aimAtOutdoorChest(game, kPileChest); // Placement is a fixture, acquisition still uses an actual picked click.
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(8, MASTERY_NOVICE)); // Twice the lock.
    auto pileTape = tapes.custom([] {
        InventoryEntry pile = vChests[kPileChest].inventory.find(kMediumPile);
        return pile ? std::optional(std::pair(pile->goldAmount, pile->IsIdentified())) : std::nullopt;
    });
    auto goldTape = tapes.gold();
    auto windowTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();

    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), kPileChest);
    ASSERT_TRUE(vChests[kPileChest].inventory.find(kMediumPile));
    clickChestCell(game, kPileChest, vChests[kPileChest].inventory.find(kMediumPile).geometry().topLeft());

    EXPECT_EQ(windowTape, tape(-1, kPileChest));
    ASSERT_EQ(pileTape.size(), 3);
    EXPECT_EQ(pileTape[0], std::pair(0, false));
    ASSERT_TRUE(pileTape[1]);
    EXPECT_GE(pileTape[1]->first, 100); // Native 0x41FD30 rolls 100 to 200 for the medium pile.
    EXPECT_LE(pileTape[1]->first, 200);
    EXPECT_TRUE(pileTape[1]->second);
    EXPECT_EQ(pileTape[2], std::nullopt);
    EXPECT_EQ(goldTape.size(), 2);
    EXPECT_EQ(goldTape.delta(), pileTape[1]->first);
}

GAME_TEST(MM8ChestTransactions, FullPackRefusesTheChestItem) {
    // A full pack refuses the Power Stone. It stays on the cursor until a click puts it back into the chest, so it is
    // never lost or doubled. The pack is filled with amber as an explicit fixture, the stone is authored chest content.
    createClassProfileHero(game);
    while (mm8::addItemById(&pParty->pCharacters[0].inventory, kAmber)) {}
    auto chestTape = tapes.custom([] { return chestCount(0, kPowerStone); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto packTape = tapes.custom([] { return packIds(); });
    auto speechTape = tapes.speeches();
    auto screenTape = tapes.screen();
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    const Pointi stoneCell = vChests[0].inventory.find(kPowerStone).geometry().topLeft();
    clickChestCell(game, 0, stoneCell);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Refused, and the hero's pack opens beside the chest.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    clickChestCell(game, 0, stoneCell);

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_CHEST_INVENTORY, SCREEN_CHEST));
    EXPECT_EQ(chestTape, tape(1, 0, 1));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone, ITEM_NULL));
    EXPECT_EQ(packTape.size(), 1);
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_NO_ROOM);
}

GAME_TEST(MM8ChestTransactions, HeldItemGoesBackWhenAnotherChestItemIsClicked) {
    // With an item on the cursor, a click on another chest item puts the held item back into the chest and leaves the
    // clicked item where it lies.
    createClassProfileHero(game);
    auto chestTape = tapes.custom([] { return chestCount(0, kPowerStone); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto othersTape = tapes.custom([] {
        std::vector<int> contents = chestContents(0);
        std::vector<int> others;
        for (size_t i = 1; i < contents.size(); i += 3)
            if (contents[i] != std::to_underlying(kPowerStone))
                others.insert(others.end(), {contents[i], contents[i + 1], contents[i + 2]});
        return others;
    });
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    clickChestCell(game, 0, vChests[0].inventory.find(kPowerStone).geometry().topLeft());
    clickChestCell(game, 0, otherGridCell(0, kPowerStone));

    EXPECT_EQ(chestTape, tape(1, 0, 1));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone, ITEM_NULL));
    EXPECT_EQ(othersTape.size(), 2); // Laid out when the chest opens, then left alone.
}

GAME_TEST(MM8ChestTransactions, HeldItemDropsIntoTheFirstCellItFits) {
    // Auto-placement searches down columns with the fix and along rows in native mode, wherever the click was.
    createClassProfileHero(game);
    const bool previous = engine->config->gameplay.FixChestVerticalPlacement.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixChestVerticalPlacement.setValue(previous); });
    auto stoneTape = tapes.custom([] { return gridCellOf(0, kPowerStone); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto speechTape = tapes.speeches();
    openDaggerWoundChest(game);

    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixChestVerticalPlacement.setValue(fixed);
        ChestInventory &inventory = vChests[0].inventory;
        ASSERT_TRUE(inventory.find(kPowerStone));
        const Item stone = *inventory.find(kPowerStone);
        inventory.clear();
        inventory.add({2, 2}, stone);
        inventory.add({0, 0}, nativeChestItem(kAmber));
        test.startTaping();
        game.tick();
        clickChestCell(game, 0, {2, 2});
        ASSERT_EQ(heldTape.back(), kPowerStone);
        const auto fits = fittingCells(0, pParty->pPickedItem.inventorySize());
        ASSERT_GE(fits.size(), 2);
        const Pointi columnFirst = *std::ranges::min_element(fits, std::less(), [](Pointi point) { return std::pair(point.x, point.y); });
        ASSERT_NE(columnFirst, fits.front());
        clickChestCell(game, 0, fits.back());
        const Pointi expected = fixed ? columnFirst : fits.front();
        EXPECT_EQ(stoneTape.back(), std::pair(expected.x, expected.y));
        EXPECT_EQ(heldTape.back(), ITEM_NULL);
        test.stopTaping();
    }
    EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone, ITEM_NULL, kPowerStone, ITEM_NULL));
    EXPECT_MISSES(speechTape.flatten(), SPEECH_NO_ROOM);
}

GAME_TEST(MM8ChestTransactions, FullChestRefusesTheHeldItemAloud) {
    // A full MM8 chest refused a held item without a word. MM8 keeps the item on the cursor and the hero says there is
    // no room.
    createClassProfileHero(game);
    auto stoneTape = tapes.custom([] { return chestCount(0, kPowerStone); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto speechTape = tapes.speeches();
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    clickChestCell(game, 0, vChests[0].inventory.find(kPowerStone).geometry().topLeft());
    fillChestAroundHeldItem(0);
    game.tick();
    clickChestCell(game, 0, Pointi(0, 0));

    EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone));
    ASSERT_EQ(stoneTape.size(), 3); // In the chest, on the cursor, then the copies that fill the chest.
    EXPECT_EQ(stoneTape.front(), 1);
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_NO_ROOM);
}

GAME_TEST(MM8ChestTransactions, LayingOutTheChestClearsItsIdentifyFlag) {
    // An MM8 chest that ships with its identify flag kept the flag after its items were laid out. MM8 identifies the
    // items, then clears the flag, and a laid-out chest keeps its layout when it is opened again.
    createClassProfileHero(game);
    auto flagsTape = tapes.custom([] { return static_cast<int>(std::to_underlying(vChests[0].flags)); });
    auto identifiedTape = tapes.custom([] { return placedItemsIdentified(0); });
    auto layoutTape = tapes.custom([] { return chestContents(0); });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();

    openDaggerWoundChest(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    openDaggerWoundChest(game);

    EXPECT_EQ(windowTape, tape(-1, 0, -1, 0));
    EXPECT_EQ(flagsTape, tape(4, 2)); // Shipped with 0x4, laid out with 0x2.
    EXPECT_EQ(identifiedTape, tape(false, true));
    EXPECT_EQ(layoutTape.size(), 2); // Shipped, then laid out once.
}

GAME_TEST(MM8ChestTransactions, DisarmSkillBonusCountsOnce) {
    // An MM8 disarm skill bonus was multiplied by the mastery multiplier. MM8 adds it once, so an Expert with a +1 item
    // falls one point short of a Ravage Roaming trap and sets it off, while an Expert one rank higher without the
    // item disarms the neighbouring chest.
    createClassProfileHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out08.odm"), Vec3f(-3832, -17998, 993), 90);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(4, MASTERY_EXPERT)); // Twice the map's lock of 4.
    aimAtOutdoorChest(game, 13);
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto hpTape = charTapes.hp(0);
    auto trapTape = tapes.custom([] { return trapSprites(); });
    test.startTaping();
    game.tick();

    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 13);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(3, MASTERY_EXPERT));
    ItemId ringId = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_RING) {
            ringId = id;
            break;
        }
    }
    ASSERT_NE(ringId, ITEM_NULL);
    Item ring;
    mm8::setItemIdIntoNull(&ring, ringId, std::to_underlying(ITEM_IDENTIFIED));
    ring.standardEnchantment = ATTRIBUTE_SKILL_TRAP_DISARM; // Granted +1 disarm equipment fixture.
    ring.standardEnchantmentStrength = 1;
    ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_RING1, ring));
    ASSERT_EQ(hero.GetDisarmTrap(), 7);
    aimAtOutdoorChest(game, kPileChest);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(windowTape, tape(-1, 13, -1));
    EXPECT_EQ(trapTape.front(), 0);
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_LT(hpTape.min(), hpTape.front());
}

GAME_TEST(MM8ChestTransactions, FailedDisarmSetsOffTheTrap) {
    // A disarm score below twice the map's lock sets the trap off and keeps the chest shut. The trap is then gone and
    // the next try opens the chest.
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE)); // A score of 1.
    auto stateTape = tapes.custom([] { return std::pair(vChests[kTempleChest].Trapped(), chestWindow()); });
    auto hpTape = charTapes.hp(0);
    auto trapTape = tapes.custom([] { return trapSprites(); });
    auto speechTape = tapes.speeches();
    test.startTaping();
    game.tick();

    pressSpace(game);
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    waitForTrapEffect(game);
    standAtEventFace(game, 85);
    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);

    EXPECT_EQ(stateTape, tape(std::pair(true, -1), std::pair(false, -1), std::pair(false, kTempleChest)));
    EXPECT_EQ(hpTape.size(), 2);
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(trapTape.front(), 0);
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_MISSES(speechTape.flatten(), SPEECH_TRAP_DISARMED);
}

GAME_TEST(MM8ChestTransactions, DisarmOpensTheTrappedChest) {
    // A disarm score of twice the map's lock removes the trap and opens the chest with the first try, without harm.
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(2, MASTERY_NOVICE)); // A score of 2.
    auto stateTape = tapes.custom([] { return std::pair(vChests[kTempleChest].Trapped(), chestWindow()); });
    auto hpTape = charTapes.hp(0);
    auto trapTape = tapes.custom([] { return trapSprites(); });
    auto speechTape = tapes.speeches();
    test.startTaping();
    game.tick();

    pressSpace(game);

    EXPECT_EQ(stateTape, tape(std::pair(true, -1), std::pair(false, kTempleChest)));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(trapTape, tape(0));
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_TRAP_DISARMED);
}

GAME_TEST(MM8ChestTransactions, SprungTrapAndTakenItemStayAfterReturn) {
    // The hero sets off the temple chest's trap, opens the chest and takes an item into the pack. After leaving the
    // temple and coming back, the chest opens with the first try, still without that item, and the pack holds it once.
    enterAbandonedTemple(game);
    const MapId temple = engine->_currentLoadedMapId;
    auto chestTape = tapes.custom([=] {
        return engine->_currentLoadedMapId == temple ? std::optional(chestContents(kTempleChest)) : std::nullopt;
    });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto packTape = tapes.custom([] { return packIds(); });
    auto hpTape = charTapes.hp(0);
    test.startTaping();
    game.tick();

    pressSpace(game); // The trap goes off.
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    waitForTrapEffect(game);
    standAtEventFace(game, 85);
    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    clickChestCell(game, kTempleChest, firstGridCell(kTempleChest, false));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(chestWindow(), -1);
    travel(game, 501); // The temple's exit to the island.
    travel(game, 501);
    standAtEventFace(game, 85);
    pressSpace(game);

    EXPECT_LT(hpTape.min(), hpTape.front());
    EXPECT_EQ(windowTape, tape(-1, kTempleChest, -1, kTempleChest));
    ASSERT_EQ(chestTape.size(), 5); // Trapped, sprung and laid out, one item lighter, away on the island, back.
    EXPECT_EQ(chestTape[0]->front(), std::to_underlying(CHEST_TRAPPED));
    EXPECT_EQ(chestTape[1]->front(), std::to_underlying(CHEST_ITEMS_PLACED));
    EXPECT_EQ(chestTape[2]->front(), std::to_underlying(CHEST_ITEMS_PLACED));
    EXPECT_EQ(chestTape[3], std::nullopt);
    EXPECT_EQ(chestTape[4], chestTape[2]);
    ASSERT_EQ(packTape.size(), 2);
    const std::vector<int> taken = removed(contentIds(*chestTape[1]), contentIds(*chestTape[2]));
    EXPECT_EQ(taken.size(), 1);
    EXPECT_EQ(removed(packTape[1], packTape[0]), taken);
}

GAME_TEST(MM8ChestTransactions, NativeChestHasOriginalPanelIconExitAndOrdinaryPartyHud) {
    createClassProfileHero(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    openDaggerWoundChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    const auto exit = std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_Exit", &GUIButton::id);
    ASSERT_NE(exit, pGUIWindow_CurrentChest->vButtons.end());
    EXPECT_EQ((*exit)->rect, Recti(514, 310, 83, 30));
    EXPECT_EQ((*exit)->vTextures.size(), 3u);
    for (const DrawnQuad &quad : std::array{
            DrawnQuad{chestTable[vChests[0].chestTypeId].textureName, {8, 23}},
            DrawnQuad{"topbar2", {0, 0}}, DrawnQuad{"ib-8pxbar", {0, 23}}, DrawnQuad{"ib-mb-a", {469, 0}},
            DrawnQuad{"evtnpc", {517, 34}}, DrawnQuad{"ticonch", {521, 38}},
            DrawnQuad{"c_close_up", {514, 310}}, DrawnQuad{"basebar", {0, 367}}})
        EXPECT_TRUE(quads.back().contains(quad)) << quad.texture;
    const auto portrait = std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Game_Character1", &GUIButton::id);
    ASSERT_NE(portrait, pGUIWindow_CurrentChest->vButtons.end());
    EXPECT_EQ((*portrait)->rect, Recti(mm8HudPortraitPosition(0), mm8HudPortraitHitSize));
    EXPECT_EQ((*portrait)->uButtonType, BUTTON_TYPE_CHARACTER);
    const Pointi cell = firstGridCell(0, false);
    const ItemId expected = vChests[0].inventory.entry(cell)->itemId;
    const Pointi origin = chestTable[vChests[0].chestTypeId].inventoryOffset;
    const Pointi pixel = origin + cell * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, pixel);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, expected);
    pParty->placeHeldItemInInventoryOrDrop();
    game.pressGuiButton("Chest_Exit");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(chestWindow(), -1);
}

GAME_TEST(MM8ChestTransactions, NativeChestCellEdgesAndBottomRowRemainClickable) {
    createClassProfileHero(game);
    openDaggerWoundChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    // Interaction fixture: a native one-cell item in the first and final rows of an already opened chest.
    auto &inventory = vChests[0].inventory;
    inventory.clear();
    Item amber;
    amber.itemId = kAmber;
    amber.SetIdentified();
    inventory.add(Pointi(0, 0), amber);
    inventory.add(Pointi(0, 8), amber);
    game.tick();
    const Pointi origin = chestTable[vChests[0].chestTypeId].inventoryOffset;
    const Pointi firstEdge = origin;
    game.pressAndReleaseButton(BUTTON_LEFT, firstEdge);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, kAmber);
    pParty->placeHeldItemInInventoryOrDrop();
    game.pressAndReleaseButton(BUTTON_LEFT, {firstEdge.x, origin.y + 9 * 32 - 1});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, kAmber);
    EXPECT_EQ(std::ranges::distance(inventory.entries()), 0);
    pParty->placeHeldItemInInventoryOrDrop();
    game.pressGuiButton("Game_Character1");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHEST_INVENTORY);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    // The right-panel icon is outside the chest grid, rather than a stretched copy of the grid.
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 180});
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressGuiButton("Chest_Exit");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8ChestTransactions, DISABLED_CaptureNativeChest) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_CHEST_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    if (std::getenv("MM8_CHEST_CAPTURE_TRAP")) {
        // Declared placement/skill fixture. Trigger the original chest and compare its real projectile across packs.
        enterAbandonedTemple(game);
        pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE));
        const int health = pParty->pCharacters[0].health;
        pressSpace(game);
        ASSERT_FALSE(vChests[kTempleChest].Trapped());
        ASSERT_EQ(chestWindow(), -1);
        const auto trap = std::ranges::find_if(pSpriteObjects, [](const SpriteObject &object) {
            return object.uObjectDescID && object.spriteId >= SPRITE_TRAP_FIRE && object.spriteId <= SPRITE_TRAP_BODY;
        });
        ASSERT_NE(trap, pSpriteObjects.end());
        ::testing::Test::RecordProperty("trap_sprite", std::to_underlying(trap->spriteId));
        ::testing::Test::RecordProperty("trap_initial_position", fmt::format("{:.6f},{:.6f},{:.6f}",
            trap->initialPosition.x, trap->initialPosition.y, trap->initialPosition.z));
        writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
        waitForTrapEffect(game);
        ASSERT_LT(pParty->pCharacters[0].health, health);
        ::testing::Test::RecordProperty("trap_health_delta", pParty->pCharacters[0].health - health);
        return;
    }
    createClassProfileHero(game);
    openDaggerWoundChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_EQ(chestWindow(), 0);
    game.moveMouse({637, 475});
    game.tick();
    const RgbaImage frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    const RgbaImage &chest = assets->getIcon(chestTable[vChests[0].chestTypeId].textureName)->rgba();
    ASSERT_EQ(chest.size(), Sizei(460, 344));
    for (Pointi sample : {Pointi(4, 4), Pointi(200, 4), Pointi(450, 200), Pointi(200, 340)})
        EXPECT_EQ(frame[sample + Pointi(8, 23)], chest[sample]);
    const RgbaImage &panel = assets->getIcon("ib-mb-A")->rgba();
    ASSERT_EQ(panel.size(), Sizei(172, 368));
    for (Pointi sample : {Pointi(11, 250), Pointi(151, 200), Pointi(11, 100)})
        EXPECT_EQ(frame[sample + Pointi(469, 0)], panel[sample]);
    ::testing::Test::RecordProperty("native_chest_canvas", "460x344 at8,23 with172x368 panel at469,0 and normal party HUD");
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    writeOffscreenCapture(path, frame);
}


namespace chest_lifetime_test {
std::string wire(int chest) {
    Chest_MM7 result{};
    captureMM8Chest(vChests[chest], mm8::liveInventoryContext(), &result);
    Blob bytes;
    serialize(result, &bytes);
    return std::string(bytes.str());
}

void warp(EngineController &game, MapId map) {
    // Declared targeted journey routing, ordinary native transition/load and complete original map material.
    game.goToGame();
    game.runGameRoutine([&] {
        autoSave(); // The native transition boundary parks the departing map even without an ordinary disk profile.
        engine->_pendingTransition = MapDestination(map, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
    });
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, map);
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Encounter isolation retains every native actor record for map parking.
}

void open(EngineController &game, int chest, int event) {
    vChests[chest].flags &= ~CHEST_TRAPPED; // Declared trap isolation, not a Disarm or trap-owner acceptance claim.
    for (int index = 0; index < std::ssize(pIndoor->faces); ++index) {
        const BLVFace &face = pIndoor->faces[index];
        if (face.eventId != event || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            for (int distance : {100, 180, 250, 320}) {
                const Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance, floor + 1);
                if (!pIndoor->GetSector(stand))
                    continue;
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(index);
                } catch (const Exception &) {
                    continue;
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(index))
                    continue;
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(2);
                ASSERT_EQ(chestWindow(), chest);
                return;
            }
        }
    }
    throw Exception("No in-range original indoor face for chest{} event{}", chest, event);
}

bool isVisibleNonGold(InventoryConstEntry entry) {
    return entry.zone() == INVENTORY_ZONE_GRID && !entry->isGold();
}

std::pair<int, int> firstOriginalChest(EngineController &game) {
    const auto events = engine->_localEventMap.enumerateTriggers(EVENT_OpenChest);
    for (int chest = 0; chest < std::ssize(vChests); ++chest) {
        for (const auto &trigger : events) {
            if (engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.chest_id != chest)
                continue;
            if (std::ranges::none_of(pIndoor->faces, [&](const BLVFace &face) {
                return face.eventId == trigger.eventId && face.Clickable() && face.facePlane.normal.xy().length() >= 0.5f;
            }))
                continue;
            open(game, chest, trigger.eventId);
            if (std::ranges::any_of(vChests[chest].inventory.entries(), isVisibleNonGold))
                return {chest, trigger.eventId};
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    throw Exception("Native indoor map has no reachable original non-gold chest source");
}

MM8ItemRecord take(EngineController &game, int chest, int padding) {
    auto entries = vChests[chest].inventory.entries();
    const auto source = std::ranges::find_if(entries, isVisibleNonGold);
    ASSERT_NE(source, entries.end());
    const auto entry = *source;
    if (padding)
        entry->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding); // Canary tags an actual original chest item before acquisition.
    const auto expected = ore_test::nativeItem(*entry);
    const int index = entry.index();
    clickChestCell(game, chest, entry.geometry().topLeft());
    ASSERT_EQ(ore_test::nativeItem(pParty->pPickedItem), expected);
    ASSERT_FALSE(vChests[chest].inventory.entry(index));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    return expected;
}
} // namespace chest_lifetime_test

GAME_TEST(MM8ChestTransactions, ActualNativeIndoorRefillPreservesAcquiredOwnersAndRestoresDistinctSourceGenerations) {
    ASSERT_NO_FATAL_FAILURE(enterAbandonedTemple(game));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(false);
    const auto island = pMapTable->GetMapInfo("out01.odm");
    const std::array maps = {pMapTable->GetMapInfo("d05.blv"), pMapTable->GetMapInfo("d10.blv")};
    ASSERT_EQ(std::to_underlying(maps[0]), 16);
    ASSERT_EQ(std::to_underlying(maps[1]), 21);
    int rows = 0;
    for (MapId map : maps) {
        SCOPED_TRACE(std::to_underlying(map));
        if (engine->_currentLoadedMapId != map)
            ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, map));
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        ScopedRollback interval(&pMapTable->pInfos[map].respawnIntervalDays, 2u);
        const auto [chest, event] = chest_lifetime_test::firstOriginalChest(game);
        const auto before = ore_test::ownedItems(*pParty);
        const auto acquired = chest_lifetime_test::take(game, chest, 0xC0 + rows);
        auto expected = before;
        expected[pParty->pCharacters.rosterIdAt(0)].push_back(acquired);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        const auto depleted = chest_lifetime_test::wire(chest);
        const int generation = pIndoor->dlv.respawnCount;
        const int last = pIndoor->dlv.lastRespawnDay;
        ASSERT_GT(last, 0);
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, island));
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, map));
        EXPECT_EQ(pIndoor->dlv.respawnCount, generation);
        EXPECT_EQ(pIndoor->dlv.lastRespawnDay, last);
        EXPECT_EQ(chest_lifetime_test::wire(chest), depleted);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, island));
        // Declared elapsed-time eligibility. Native loader receives exactly its equality boundary, not a forced refill result.
        pParty->GetPlayingTime() = Time::fromDays(last + 1);
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, map));
        ASSERT_EQ(pIndoor->dlv.respawnCount, generation + 1);
        EXPECT_EQ(pIndoor->dlv.lastRespawnDay, last + 2);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        for (const Chest &source : vChests)
            for (const auto entry : source.inventory.entries())
                EXPECT_NE(ore_test::nativeItem(*entry), acquired); // A retained acquired owner is not copied into the refilled map.
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::open(game, chest, event));
        const auto fresh = chest_lifetime_test::take(game, chest, 0);
        expected[pParty->pCharacters.rosterIdAt(0)].push_back(fresh);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        const auto secondDepleted = chest_lifetime_test::wire(chest);
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, island));
        ASSERT_NO_FATAL_FAILURE(chest_lifetime_test::warp(game, map));
        EXPECT_EQ(pIndoor->dlv.respawnCount, generation + 1);
        EXPECT_EQ(chest_lifetime_test::wire(chest), secondDepleted);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        ++rows;
    }
    EXPECT_EQ(rows, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_indoor_refill_rows", rows);
}

GAME_TEST(MM8ChestTransactions, ItemNameLeavesTheStatusBarWithTheMouse) {
    // An item's name stayed on the status bar after the mouse moved off it in the chest window.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    openDaggerWoundChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    const Pointi origin = chestTable[vChests[0].chestTypeId].inventoryOffset;
    const Pointi item = firstGridCell(0, false);
    const std::string name = vChests[0].inventory.entry(item)->GetDisplayName();
    std::optional<Pointi> empty;
    const Sizei grid = vChests[0].inventory.gridSize();
    for (int y = 0; y < grid.h && !empty; y++)
        for (int x = 0; x < grid.w && !empty; x++)
            if (!vChests[0].inventory.entry(Pointi(x, y)))
                empty = Pointi(x, y);
    ASSERT_TRUE(empty);
    auto status = tapes.statusBar();
    game.moveMouse(origin + *empty * 32 + Pointi(16, 16));
    for (int frame = 0; frame < 30 && !engine->_statusBar->get().empty(); ++frame)
        game.tick(); // A message the chest left on the status bar runs out.
    ASSERT_EQ(engine->_statusBar->get(), "");
    test.startTaping();
    game.moveMouse(origin + item * 32 + Pointi(16, 16));
    game.tick();
    game.moveMouse(origin + *empty * 32 + Pointi(16, 16));
    game.tick();
    EXPECT_EQ(status, tape(name, std::string()));
}

GAME_TEST(MM8ChestTransactions, ItemThatDoesNotFitIsOnTheNextPage) {
    // Items that didn't fit a chest's grid never appeared. The first Dagger Wound chest is packed with Amber until a
    // Zircon has no room. With the fix the chest screen has a page button, the Zircon is on the second page and the
    // party takes it from there. Without the fix there is no page button and the Zircon is never shown.
    for (bool fix : {false, true}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixChestOverflow.setValue(fix);
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(packChestPastAZircon(0));
        const Sizei grid = vChests[0].inventory.gridSize();
        const std::string zirconIcon = pItemTable->items[kZircon].iconName;
        const std::string amberIcon = pItemTable->items[kAmber].iconName;
        const auto zircons = [&](const AccessibleVector<DrawnQuad> &quads) {
            return quads.count([&](const DrawnQuad &quad) { return quad.texture == zirconIcon; });
        };
        const auto ambers = [&](const AccessibleVector<DrawnQuad> &quads) {
            return quads.count([&](const DrawnQuad &quad) { return quad.texture == amberIcon; });
        };
        auto pageButtonTape = tapes.custom([] { return chestPageButton() != nullptr; });
        auto pageTape = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->page() : -1; });
        auto chestTape = tapes.custom([] { return chestCount(0, kZircon); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto quadsTape = tapes.hudQuads();
        auto screenTape = tapes.screen();
        test.startTaping();

        openDaggerWoundChest(game);
        const auto firstPage = quadsTape.back();
        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST));
        EXPECT_EQ(zircons(firstPage), 0);
        EXPECT_EQ(ambers(firstPage), grid.w * grid.h);
        if (!fix) {
            EXPECT_EQ(pageButtonTape, tape(false));
            EXPECT_EQ(pageTape, tape(-1, 0));
            EXPECT_EQ(chestTape, tape(1));
            EXPECT_EQ(heldTape, tape(ITEM_NULL));
            continue;
        }
        game.pressGuiButton("Chest_NextPage");
        game.tick();
        const auto secondPage = quadsTape.back();
        clickChestCell(game, 0, Pointi(0, 0)); // The Zircon's cell on the second page.

        EXPECT_EQ(zircons(secondPage), 1);
        EXPECT_EQ(ambers(secondPage), 0);
        EXPECT_EQ(pageButtonTape, tape(false, true, false));
        EXPECT_EQ(pageTape, tape(-1, 0, 1, 0));
        EXPECT_EQ(chestTape, tape(1, 0));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, kZircon));
        EXPECT_EQ(ambers(quadsTape.back()), grid.w * grid.h); // Back on the first page.
    }
}

GAME_TEST(MM8ChestTransactions, QuestItemIsLaidOutBeforeTheItemsAheadOfIt) {
    // A quest item listed after enough other items to fill a chest's grid was left off the grid, so a chest could hide
    // the item a quest needs. The first Dagger Wound chest is packed with Amber ahead of its Power Stone. The stone is
    // on the first page in both overflow modes and the party takes it from there.
    for (bool fix : {false, true}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixChestOverflow.setValue(fix);
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(packChestPastItsPowerStone(0));
        const Sizei grid = vChests[0].inventory.gridSize();
        const Sizei stoneSize = vChests[0].inventory.find(kPowerStone)->inventorySize();
        const std::string stoneIcon = pItemTable->items[kPowerStone].iconName;
        const std::string amberIcon = pItemTable->items[kAmber].iconName;
        auto stoneCellTape = tapes.custom([] { return gridCellOf(0, kPowerStone); });
        auto packTape = tapes.custom([] { return packCount(kPowerStone); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto quadsTape = tapes.hudQuads();
        auto screenTape = tapes.screen();
        test.startTaping();

        openDaggerWoundChest(game);
        const auto firstPage = quadsTape.back();
        const std::pair<int, int> stoneCell = stoneCellTape.back();
        ASSERT_NE(stoneCell, std::pair(-1, -1));
        clickChestCell(game, 0, Pointi(stoneCell.first, stoneCell.second));

        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST));
        EXPECT_EQ(firstPage.count([&](const DrawnQuad &quad) { return quad.texture == stoneIcon; }), 1);
        EXPECT_EQ(firstPage.count([&](const DrawnQuad &quad) { return quad.texture == amberIcon; }),
                  grid.w * grid.h - stoneSize.w * stoneSize.h);
        EXPECT_EQ(stoneCellTape, tape(std::pair(-1, -1), stoneCell, std::pair(-1, -1)));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone));
        EXPECT_EQ(packTape, tape(0));
    }
}

GAME_TEST(MM8ChestTransactions, CrowdedChestShowsTheMoreValuableGemFirst) {
    // A more valuable gem went under the grid when cheaper gems were earlier in the chest record.
    const bool previous = engine->config->gameplay.FixChestPacking.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixChestPacking.setValue(previous); });
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        engine->config->gameplay.FixChestPacking.setValue(fixed);
        createClassProfileHero(game);
        auto &inventory = vChests[0].inventory;
        const Sizei grid = inventory.gridSize();
        inventory.clear();
        const Item zircon = nativeChestItem(kZircon);
        for (int cell = 0; cell < grid.w * grid.h; ++cell)
            inventory.stash(zircon);
        inventory.stash(nativeChestItem(kAmber));
        auto amber = tapes.custom([] { return gridCellOf(0, kAmber); });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();
        openDaggerWoundChest(game);
        ASSERT_EQ(chestWindow(), 0);
        const auto [x, y] = amber.back();
        if (fixed) {
            ASSERT_GE(x, 0);
            clickChestCell(game, 0, {x, y});
            EXPECT_EQ(held, tape(ITEM_NULL, kAmber));
        } else {
            EXPECT_EQ(amber, tape(std::pair(-1, -1)));
            EXPECT_EQ(held, tape(ITEM_NULL));
        }
        test.stopTaping();
    }
}

GAME_TEST(MM8ChestTransactions, QuestItemGetsTheFirstCellEvenWhenBothItemsFit) {
    // A gem got the first slot in a chest with space for both it and the Power Stone.
    auto &policy = engine->config->gameplay.FixChestQuestItemsFirst;
    const bool previous = policy.value();
    ScopeGuard restore([&] { policy.setValue(previous); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        policy.setValue(fixed);
        createClassProfileHero(game);
        auto &chest = vChests[0];
        const auto stone = chest.inventory.find(kPowerStone);
        ASSERT_TRUE(stone);
        const Item authored = *stone;
        chest.inventory.clear();
        chest.inventory.stash(nativeChestItem(kAmber));
        chest.inventory.stash(authored);

        game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
        game.pointMouseAtFace(3391);
        auto stoneCell = tapes.custom([] { return gridCellOf(0, kPowerStone); });
        auto amberCell = tapes.custom([] { return gridCellOf(0, kAmber); });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();
        SequentialRandomEngine sequential;
        sequential.seed(255); // The shuffled anchor order is row-major.
        {
            ScopedRollback<RandomEngine *> rng(&grng, &sequential);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        }
        ASSERT_EQ(chestWindow(), 0);
        const std::pair<int, int> expectedStone(fixed ? 0 : 1, 0);
        const std::pair<int, int> expectedAmber(fixed ? authored.inventorySize().w : 0, 0);
        ASSERT_EQ(stoneCell.back(), expectedStone);
        clickChestCell(game, 0, Pointi(expectedStone.first, expectedStone.second));
        test.stopTaping();
        EXPECT_EQ(stoneCell, tape(std::pair(-1, -1), expectedStone, std::pair(-1, -1)));
        EXPECT_EQ(amberCell, tape(std::pair(-1, -1), expectedAmber));
        EXPECT_EQ(held, tape(ITEM_NULL, kPowerStone));
    }
}

GAME_TEST(MM8ChestTransactions, CompactLootKeepsTheSpaceForAValuableTallItem) {
    // A shuffled gold pile could use the only slot for a valuable tall item, even though the pile fit elsewhere.
    createClassProfileHero(game);
    const bool previous = engine->config->gameplay.FixChestPacking.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixChestPacking.setValue(previous); });
    engine->config->gameplay.FixChestPacking.setValue(true);
    ChestInventory &inventory = vChests[0].inventory;
    const Sizei grid = inventory.gridSize();
    const Pointi bottom(grid.w - 1, grid.h - 1);
    const Pointi tallAnchor = bottom - Pointi(0, 1);
    const Pointi sharedGoldAnchor = bottom - Pointi(1, 0);
    ASSERT_GE(grid.w, 3);
    ASSERT_GE(grid.h, 2);
    ASSERT_FALSE(vChests[0].Initialized());
    ItemId tall = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].rarity == RARITY_COMMON && pItemTable->items[id].baseValue > 250 &&
            pItemTable->items[id].baseValue < 10000 && Item(id).inventorySize() == Sizei(1, 2)) {
            tall = id;
            break;
        }
    ASSERT_NE(tall, ITEM_NULL);
    inventory.clear();
    const Item amber = nativeChestItem(kAmber);
    for (int y = 0; y < grid.h; ++y)
        for (int x = 0; x < grid.w; ++x) {
            const Pointi cell(x, y);
            if (cell != Pointi(0, 0) && cell != Pointi(1, 0) && cell != tallAnchor && cell != bottom && cell != sharedGoldAnchor)
                inventory.add(cell, amber);
        }
    Item gold = nativeChestItem(kMediumPile);
    gold.goldAmount = 10000;
    ASSERT_EQ(gold.inventorySize(), Sizei(2, 1));
    inventory.stash(gold);
    inventory.stash(nativeChestItem(tall));
    inventory.stash(nativeChestItem(kZircon));

    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    auto itemCell = tapes.custom([tall] { return gridCellOf(0, tall); });
    auto goldCell = tapes.custom([] { return gridCellOf(0, kMediumPile); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    SequentialRandomEngine sequential;
    sequential.seed(1); // The shuffled scan starts at the bottom row's last two cells.
    RandomEngine *previousRandom = grng;
    {
        ScopeGuard restoreRandom([&] { grng = previousRandom; });
        grng = &sequential;
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(chestWindow(), 0);
    EXPECT_EQ(goldCell, tape(std::pair(-1, -1), std::pair(0, 0)));
    ASSERT_EQ(itemCell, tape(std::pair(-1, -1), std::pair(tallAnchor.x, tallAnchor.y)));
    clickChestCell(game, 0, tallAnchor);
    EXPECT_EQ(held, tape(ITEM_NULL, tall));
}

GAME_TEST(MM8ChestTransactions, UnopenedChestArtifactCanBeFoundAgainAfterARefill) {
    // An artifact rolled in a chest the party never opened stayed on the found list after the map refilled. The refill
    // threw the chest's items away, so no chest could roll that artifact again.
    const MapId desert = pMapTable->GetMapInfo("out04.odm");
    const MapId dungeon = pMapTable->GetMapInfo("d13.blv");
    constexpr int dungeonDoor = 501; // Ironsand Desert's door to d13.blv, and d13.blv's way out.
    const bool initial = engine->config->gameplay.FixUnopenedChestArtifacts.value();
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixUnopenedChestArtifacts.setValue(initial);
                     engine->config->debug.NoActors.setValue(noActors));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        engine->config->gameplay.FixUnopenedChestArtifacts.setValue(fixed);
        engine->config->debug.NoActors.setValue(true);
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.teleportTo(desert, Vec3f(5888, 9984, 192), 180);
        game.goToGame();
        ScopedRollback refill(&pMapTable->pInfos[desert].respawnIntervalDays, 0u);
        auto mapTape = tapes.map();
        auto chestTape = tapes.custom([=] { return engine->_currentLoadedMapId == desert ? std::optional(chestArtifacts()) : std::nullopt; });
        auto foundTape = tapes.custom([] { return foundArtifacts(); });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, dungeonDoor, dungeon));
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, dungeonDoor, desert));
        test.stopTaping();
        EXPECT_EQ(mapTape, tape(desert, dungeon, desert));
        ASSERT_TRUE(chestTape.front() && chestTape.back());
        ASSERT_FALSE(chestTape.front()->empty());
        for (int artifact : *chestTape.front()) {
            SCOPED_TRACE(artifact);
            EXPECT_TRUE(std::ranges::contains(foundTape.front(), artifact));
            const bool rolledAgain = std::ranges::contains(*chestTape.back(), artifact);
            EXPECT_EQ(std::ranges::contains(foundTape.back(), artifact), !fixed || rolledAgain);
        }
        for (int artifact : *chestTape.back())
            EXPECT_TRUE(std::ranges::contains(foundTape.back(), artifact));
    }
}
