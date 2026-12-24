#include "RefillArtifacts.h"

#include <algorithm>
#include <bit>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM6/MM6ChestRecordTransaction.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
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

bool isPreplacedRandomArtifact(GameTitle title, ItemId itemId) {
    const int id = std::to_underlying(itemId);
    switch (title) {
    case GameTitle::MM6:
        return id == 400 || (id >= 412 && id <= 414);
    case GameTitle::MM7:
        return false;
    case GameTitle::MM8:
        return id == 510 || id == 512 || id == 532;
    }
    return false;
}

/**
 * @param itemId                        Item.
 * @return                              Whether the running title's item table classes the item as an artifact, a
 *                                      relic or a special item, of which a world holds one copy.
 */
static bool isUniqueItem(ItemId itemId) {
    return itemId >= ITEM_FIRST_VALID && itemId <= ITEM_LAST_TABLE_ROW && pItemTable->items[itemId].rarity != RARITY_COMMON;
}

static bool isGroundItem(const SpriteObject &sprite) {
    return sprite.uObjectDescID && !(sprite.uAttributes & (SPRITE_MISSILE | SPRITE_REMOVED));
}

/**
 * @param attributes                    Attributes of a ground item.
 * @param initialPosition               Where the item was created.
 * @param artifactSpawns                What `refillArtifactSpawns` returned for the map.
 * @return                              Whether an artifact spawn point placed the item and the party never moved it.
 */
static bool isSpawnedArtifact(SpriteAttributes attributes, Vec3f initialPosition, std::span<const Vec3f> artifactSpawns) {
    return !(attributes & SPRITE_DROPPED_BY_PLAYER) && std::ranges::contains(artifactSpawns, initialPosition);
}

std::vector<Vec3f> refillArtifactSpawns(const MapData &mapData, std::span<const SpawnPoint> spawns) {
    std::vector<Vec3f> result;
    for (const SpawnPoint &spawn : spawns)
        if (refillKeepsSpawnedArtifact(mapData, spawn))
            result.push_back(spawn.position);
    return result;
}

bool refillKeepsSpawnedArtifact(const MapData &mapData, const SpawnPoint &spawn) {
    return engine->config->gameplay.FixPersistentArtifactLoot.value() && isArtifactSpawn(mapData, spawn);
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

void collectRefillArtifacts(std::span<const Actor> actors, std::span<const SpriteObject> sprites,
                            std::span<const Vec3f> artifactSpawns, RefillArtifacts *kept) {
    const bool keepMapLoot = allArtifactsModEnabled();
    for (const SpriteObject &sprite : sprites) {
        if (!isGroundItem(sprite) || sprite.containing_item.itemId == ITEM_NULL)
            continue;
        if (!isSpawnedArtifact(sprite.uAttributes, sprite.initialPosition, artifactSpawns) &&
            !(keepMapLoot && isArtifactOrRelicItem(sprite.containing_item.itemId)))
            continue;
        SpriteObject &copy = kept->groundItems.emplace_back(sprite);
        copy.spriteId = pItemTable->items[sprite.containing_item.itemId].spriteId; // MM8 map records can hold a stale sprite.
        copy.uObjectDescID = pObjectTable->ObjectIDByItemID(copy.spriteId);
    }
    for (const Actor &actor : actors) {
        if ((actor.aiState == Dead || actor.aiState == Dying) &&
            ((actor.attributes & ACTOR_CORPSE_LOOT_ROLLED) || actor.mayRollArtifactLoot() ||
             (engine->config->gameplay.FixPersistentArtifactLoot.value() && actor.carriesArtifact()))) {
            kept->corpses.push_back(actor);
            continue;
        }
        if (!keepMapLoot)
            continue;
        if (isArtifactOrRelicItem(actor.carriedItemId))
            kept->groundItems.push_back(groundSprite(droppedCarriedItem(actor.carriedItemId), actor.pos, actor.sectorId));
        for (const Item &item : actor.items)
            if (isArtifactOrRelicItem(item.itemId))
                kept->groundItems.push_back(groundSprite(item, actor.pos, actor.sectorId));
    }
}

RefillArtifacts collectRefillArtifacts(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                       std::span<const Chest_MM7> chests, std::span<const Vec3f> artifactSpawns) {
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

    const bool keepMapLoot = allArtifactsModEnabled();
    const bool keepCorpses = engine->config->gameplay.FixPersistentArtifactLoot.value();
    std::vector<Actor> holders;
    for (const Actor_MM7 &record : actors) {
        const bool corpse = static_cast<AIState>(record.aiState) == Dead || static_cast<AIState>(record.aiState) == Dying;
        const bool rolled = ActorAttributes(record.attributes) & ACTOR_CORPSE_LOOT_ROLLED;
        const bool hasArtifact = isArtifactOrRelicItem(static_cast<ItemId>(record.carriedItemId)) ||
            std::ranges::any_of(record.items, holdsArtifact);
        const bool eligible = corpse && keepCorpses && (hasArtifact ||
            (static_cast<ItemTreasureLevel>(record.monsterInfo.treasureLevel) == ITEM_TREASURE_LEVEL_6 &&
             static_cast<RandomItemType>(record.monsterInfo.treasureType) == RANDOM_ITEM_ANY &&
             record.monsterInfo.treasureDropChance > 0));
        if (!eligible && !(corpse && rolled) && !(keepMapLoot && hasArtifact))
            continue;
        Actor &actor = holders.emplace_back();
        if (mm8)
            reconstructMM8Actor(record, &actor, mm8::liveInventoryContext());
        else
            reconstruct(record, &actor);
    }
    std::vector<SpriteObject> grounded;
    for (const SpriteObject_MM7 &record : sprites) {
        const SpriteAttributes attributes(record.uAttributes);
        if (!record.objectDescId || (attributes & (SPRITE_MISSILE | SPRITE_REMOVED)) ||
            (!(keepMapLoot && holdsArtifact(record.containing_item)) &&
             !isSpawnedArtifact(attributes, record.initialPosition.toFloat(), artifactSpawns)))
            continue;
        SpriteObject &sprite = grounded.emplace_back();
        if (mm8)
            reconstructMM8SpriteObject(record, &sprite, mm8::liveInventoryContext());
        else
            reconstruct(record, &sprite);
    }

    RefillArtifacts result;
    collectRefillArtifacts(holders, grounded, artifactSpawns, &result);
    if (engine->config->gameplay.FixPersistentArtifactLoot.value()) {
        std::set<ItemId> &unique = result.uniqueItemsBefore.emplace();
        auto note = [&](int itemId) {
            if (isUniqueItem(static_cast<ItemId>(itemId)))
                unique.insert(static_cast<ItemId>(itemId));
        };
        for (const Chest_MM7 &chest : chests)
            for (const Item_MM7 &record : chest.items)
                note(record.itemId);
        for (const SpriteObject_MM7 &record : sprites)
            if (record.objectDescId && !(SpriteAttributes(record.uAttributes) & (SPRITE_MISSILE | SPRITE_REMOVED)))
                note(record.containing_item.itemId);
        for (const Actor_MM7 &record : actors) {
            note(record.carriedItemId);
            for (const Item_MM7 &item : record.items)
                note(item.itemId);
        }
    }
    if (!keepMapLoot)
        return result;
    for (int chestId = 0; chestId < static_cast<int>(chests.size()); ++chestId)
        for (const Item_MM7 &record : chests[chestId].items)
            if (holdsArtifact(record))
                result.chestItems.emplace_back(chestId, worldItem(record));
    return result;
}

void collectMM6RefillUniqueItems(std::span<const Actor> actors, std::span<const SpriteObject> sprites,
                                 std::span<const std::uint8_t> chestSection, RefillArtifacts *kept) {
    if (!engine->config->gameplay.FixPersistentArtifactLoot.value())
        return;
    const std::optional<std::vector<int>> chestItems = mm6::chestSectionItemIds(chestSection);
    if (!chestItems)
        throw Exception("The MM6 map's chest part is malformed");
    std::set<ItemId> &unique = kept->uniqueItemsBefore.emplace();
    auto note = [&](ItemId itemId) {
        if (isUniqueItem(itemId))
            unique.insert(itemId);
    };
    for (int id : *chestItems)
        note(static_cast<ItemId>(id));
    for (const SpriteObject &sprite : sprites)
        if (isGroundItem(sprite))
            note(sprite.containing_item.itemId);
    for (const Actor &actor : actors) {
        note(actor.carriedItemId);
        for (const Item &item : actor.items)
            note(item.itemId);
    }
}

bool dropTakenMM6ChestItems(const RefillArtifacts &kept, std::span<std::uint8_t> respawnedSection) {
    if (!kept.uniqueItemsBefore)
        return true;
    return mm6::dropRespawnedChestItems(respawnedSection, [&](int id) {
        return isUniqueItem(static_cast<ItemId>(id)) && !kept.uniqueItemsBefore->contains(static_cast<ItemId>(id));
    });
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
    if (kept.uniqueItemsBefore) {
        for (int i = 0; i < static_cast<int>(pSpriteObjects.size()); ++i) {
            SpriteObject &sprite = pSpriteObjects[i];
            if (isGroundItem(sprite) && isUniqueItem(sprite.containing_item.itemId) &&
                !kept.uniqueItemsBefore->contains(sprite.containing_item.itemId)) {
                sprite.containing_item.Reset(); // MM8 keeps the record when the map is left, and its next load shows the item again.
                SpriteObject::Remove(i);
            }
        }
        const auto taken = [&](InventoryConstEntry entry) {
            return isUniqueItem(entry->itemId) && !kept.uniqueItemsBefore->contains(entry->itemId);
        };
        for (Chest &chest : vChests) {
            for (auto entries = chest.inventory.entries(); std::ranges::any_of(entries, taken); entries = chest.inventory.entries())
                chest.inventory.take(*std::ranges::find_if(entries, taken));
        }
    }

    std::set<ItemId> onCorpses;
    for (const Actor &corpse : kept.corpses) {
        if (isArtifactOrRelicItem(corpse.carriedItemId))
            onCorpses.insert(corpse.carriedItemId);
        for (const Item &item : corpse.items)
            if (isArtifactOrRelicItem(item.itemId))
                onCorpses.insert(item.itemId);
    }
    for (Actor &actor : pActors) {
        if (onCorpses.contains(actor.carriedItemId))
            actor.carriedItemId = ITEM_NULL;
        for (Item &item : actor.items)
            if (onCorpses.contains(item.itemId))
                item.Reset();
    }
    for (const Actor &corpse : kept.corpses) {
        Actor &restored = pActors.emplace_back(corpse);
        restored.id = pActors.size() - 1;
    }
    std::set<ItemId> present = mapArtifacts();
    for (const auto &[chestId, item] : kept.chestItems) {
        if (present.contains(item.itemId))
            continue;
        ChestInventory &inventory = vChests[chestId].inventory;
        if (inventory.tryAdd(item) || inventory.tryStash(item))
            continue;
        InventoryEntry ordinary;
        for (InventoryEntry entry : inventory.entries())
            if (!ordinary && !isArtifactOrRelicItem(entry->itemId))
                ordinary = entry;
        if (!ordinary)
            throw Exception("The refilled chest {} has no record left for item {}", chestId, std::to_underlying(item.itemId));
        inventory.take(ordinary); // A freshly rolled item gives way to the kept artifact.
        inventory.stash(item);
    }
    for (const SpriteObject &sprite : kept.groundItems)
        if (present.insert(sprite.containing_item.itemId).second)
            pSpriteObjects.push_back(sprite);
}

std::set<ItemId> carriedArtifacts(std::span<const Actor_MM7> actors) {
    std::set<ItemId> result;
    for (const Actor_MM7 &record : actors)
        if (isArtifactOrRelicItem(static_cast<ItemId>(record.carriedItemId)))
            result.insert(static_cast<ItemId>(record.carriedItemId));
    return result;
}

std::set<ItemId> carriedArtifacts(std::span<const Actor> actors) {
    std::set<ItemId> result;
    for (const Actor &actor : actors)
        if (isArtifactOrRelicItem(actor.carriedItemId))
            result.insert(actor.carriedItemId);
    return result;
}

/**
 * @param itemId                        Artifact or relic.
 * @return                              The running title's generated flag for the item, or `std::nullopt` when its
 *                                      generated list has no place for it, like MM7's Hermes' Sandals.
 */
static std::optional<bool> generatedFlag(ItemId itemId) {
    const int number = std::to_underlying(itemId);
    switch (engine->gameTitle()) {
    case GameTitle::MM6:
        if (number >= 400 && number < 430)
            return mm6::chestTitleState().generatedArtifactFlags[number - 400] != 0;
        break;
    case GameTitle::MM7:
        if (itemId >= ITEM_FIRST_SPAWNABLE_ARTIFACT && itemId <= ITEM_LAST_SPAWNABLE_ARTIFACT)
            return pParty->isArtifactGenerated[itemId];
        break;
    case GameTitle::MM8:
        if (const int index = mm8::artifactCollectionIndex(itemId); index >= 0)
            return pParty->mm8GeneratedArtifacts[index];
        break;
    }
    return std::nullopt;
}

static void markGenerated(ItemId itemId) {
    const int number = std::to_underlying(itemId);
    switch (engine->gameTitle()) {
    case GameTitle::MM6:
        if (number >= 400 && number < 430)
            mm6::chestTitleState().generatedArtifactFlags[number - 400] = 1;
        break;
    case GameTitle::MM7:
        if (itemId >= ITEM_FIRST_SPAWNABLE_ARTIFACT && itemId <= ITEM_LAST_SPAWNABLE_ARTIFACT)
            pParty->isArtifactGenerated[itemId] = true;
        break;
    case GameTitle::MM8:
        if (const int index = mm8::artifactCollectionIndex(itemId); index >= 0)
            pParty->mm8GeneratedArtifacts[index] = true;
        break;
    }
}

void settleRespawnedCarriedArtifacts(const std::optional<std::set<ItemId>> &carriedBefore) {
    for (Actor &actor : pActors) {
        if (!isArtifactOrRelicItem(actor.carriedItemId))
            continue;
        const bool elsewhere = carriedBefore ? !carriedBefore->contains(actor.carriedItemId) : generatedFlag(actor.carriedItemId).value_or(false);
        if (elsewhere)
            actor.carriedItemId = ITEM_NULL;
        else
            markGenerated(actor.carriedItemId);
    }
}
