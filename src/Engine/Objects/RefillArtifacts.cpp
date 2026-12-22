#include "RefillArtifacts.h"

#include <algorithm>
#include <bit>
#include <set>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "Utility/Exception.h"

bool allArtifactsModEnabled() {
    switch (engine->gameTitle()) {
    case GameTitle::MM6:
        return mm6::mods::allArtifactsEnabled(GameTitle::MM6);
    case GameTitle::MM7:
        return mm7::mods::allArtifactsStorageEnabled(GameTitle::MM7);
    case GameTitle::MM8:
        return mm8::mods::allArtifactsEnabled(GameTitle::MM8);
    }
    return false;
}

bool isArtifactOrRelicItem(ItemId itemId) {
    if (itemId < ITEM_FIRST_VALID || itemId > ITEM_LAST_TABLE_ROW)
        return false;
    const ItemRarity rarity = pItemTable->items[itemId].rarity;
    return rarity == RARITY_ARTIFACT || rarity == RARITY_RELIC;
}

static bool isGroundItem(const SpriteObject &sprite) {
    return sprite.uObjectDescID && !(sprite.uAttributes & (SPRITE_MISSILE | SPRITE_REMOVED));
}

static SpriteObject groundSprite(const Item &item, Vec3f position, int sectorId) {
    SpriteObject sprite;
    sprite.containing_item = item;
    sprite.spriteId = pItemTable->items[item.itemId].spriteId;
    sprite.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite.spriteId);
    sprite.vPosition = position;
    sprite.initialPosition = position;
    sprite.uSectorID = sectorId;
    return sprite;
}

void collectRefillArtifacts(std::span<const Actor> actors, std::span<const SpriteObject> sprites, RefillArtifacts *kept) {
    for (const SpriteObject &sprite : sprites) {
        if (!isGroundItem(sprite) || !isArtifactOrRelicItem(sprite.containing_item.itemId))
            continue;
        SpriteObject &copy = kept->groundItems.emplace_back(sprite);
        copy.spriteId = pItemTable->items[sprite.containing_item.itemId].spriteId; // MM8 map records can hold a stale sprite.
        copy.uObjectDescID = pObjectTable->ObjectIDByItemID(copy.spriteId);
    }
    for (const Actor &actor : actors) {
        if (isArtifactOrRelicItem(actor.carriedItemId))
            kept->groundItems.push_back(groundSprite(droppedCarriedItem(actor.carriedItemId), actor.pos, actor.sectorId));
        for (const Item &item : actor.items)
            if (isArtifactOrRelicItem(item.itemId))
                kept->groundItems.push_back(groundSprite(item, actor.pos, actor.sectorId));
    }
}

RefillArtifacts collectRefillArtifacts(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                       std::span<const Chest_MM7> chests) {
    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    auto worldItem = [mm8](const Item_MM7 &record) {
        Item item;
        if (mm8)
            applyMM8WorldItem(std::bit_cast<MM8ItemRecord>(record), mm8::liveInventoryContext(), &item);
        else
            reconstruct(record, &item);
        return item;
    };
    auto holdsArtifact = [](const Item_MM7 &record) { return isArtifactOrRelicItem(static_cast<ItemId>(record.itemId)); };

    std::vector<Actor> holders;
    for (const Actor_MM7 &record : actors) {
        if (!isArtifactOrRelicItem(static_cast<ItemId>(record.carriedItemId)) && !std::ranges::any_of(record.items, holdsArtifact))
            continue;
        Actor &actor = holders.emplace_back();
        if (mm8)
            reconstructMM8Actor(record, &actor, mm8::liveInventoryContext());
        else
            reconstruct(record, &actor);
    }
    std::vector<SpriteObject> grounded;
    for (const SpriteObject_MM7 &record : sprites) {
        if (!record.objectDescId || (SpriteAttributes(record.uAttributes) & (SPRITE_MISSILE | SPRITE_REMOVED)) ||
            !holdsArtifact(record.containing_item))
            continue;
        SpriteObject &sprite = grounded.emplace_back();
        if (mm8)
            reconstructMM8SpriteObject(record, &sprite, mm8::liveInventoryContext());
        else
            reconstruct(record, &sprite);
    }

    RefillArtifacts result;
    collectRefillArtifacts(holders, grounded, &result);
    for (int chestId = 0; chestId < static_cast<int>(chests.size()); ++chestId)
        for (const Item_MM7 &record : chests[chestId].items)
            if (holdsArtifact(record))
                result.chestItems.emplace_back(chestId, worldItem(record));
    return result;
}

/**
 * @return                              The artifacts and relics in the loaded map's chests, on its ground and held by
 *                                      its monsters and corpses.
 */
static std::set<ItemId> mapArtifacts() {
    std::set<ItemId> result;
    auto note = [&](ItemId itemId) {
        if (isArtifactOrRelicItem(itemId))
            result.insert(itemId);
    };
    for (const Chest &chest : vChests)
        for (InventoryConstEntry entry : chest.inventory.entries())
            note(entry->itemId);
    for (const SpriteObject &sprite : pSpriteObjects)
        if (isGroundItem(sprite))
            note(sprite.containing_item.itemId);
    for (const Actor &actor : pActors) {
        note(actor.carriedItemId);
        for (const Item &item : actor.items)
            note(item.itemId);
    }
    return result;
}

void restoreRefillArtifacts(const RefillArtifacts &kept) {
    const std::set<ItemId> present = mapArtifacts();
    for (const auto &[chestId, item] : kept.chestItems) {
        if (present.contains(item.itemId))
            continue;
        ChestInventory &inventory = vChests[chestId].inventory;
        if (!inventory.tryAdd(item) && !inventory.tryStash(item))
            throw Exception("The refilled chest {} has no record left for item {}", chestId, std::to_underlying(item.itemId));
    }
    for (const SpriteObject &sprite : kept.groundItems)
        if (!present.contains(sprite.containing_item.itemId))
            pSpriteObjects.push_back(sprite);
}
