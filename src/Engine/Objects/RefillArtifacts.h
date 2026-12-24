#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/SpawnPoint.h"

#include "Library/Geometry/Vec.h"

struct Actor_MM7;
struct MapData;
struct Chest_MM7;
struct SpriteObject_MM7;

/**
 * Artifacts and relics of a map that a timed refill keeps where they were.
 */
struct RefillArtifacts {
    std::vector<std::pair<int, Item>> chestItems; // Index of the chest and the item it held.
    std::vector<SpriteObject> groundItems; // Items on the ground, and the items of monsters and corpses where they stood.

    std::vector<Actor> corpses;

    /** Artifacts, relics and special items anywhere on the map before the refill, while
     *  `gameplay.fix_persistent_artifact_loot` is on. The refilled map's own copies of other such items go. */
    std::optional<std::set<ItemId>> uniqueItemsBefore;
};

/**
 * @return                              Whether the running title's All Artifacts mod is on. A timed refill then keeps
 *                                      every artifact and relic of the map where it was, and Wizard Eye shows them on
 *                                      the minimap.
 */
bool allArtifactsModEnabled();

/**
 * @param itemId                        Item.
 * @return                              Whether the running title's item table classes the item as an artifact or a
 *                                      relic.
 */
bool isArtifactOrRelicItem(ItemId itemId);

/**
 * @param title                         Running title.
 * @param itemId                        Candidate from the random pool.
 * @return                              Whether a shipped map places the candidate and the title does not already
 *                                      reserve it at the start of a game.
 */
bool isPreplacedRandomArtifact(GameTitle title, ItemId itemId);

/**
 * @param mapData                       Map.
 * @param spawns                        The map's spawn points.
 * @return                              Positions of the map's artifact spawn points (`isArtifactSpawn`) while
 *                                      `gameplay.fix_persistent_artifact_loot` is on, nothing while it's off.
 */
std::vector<Vec3f> refillArtifactSpawns(const MapData &mapData, std::span<const SpawnPoint> spawns);

/**
 * @param mapData                       Map.
 * @param spawn                         One of the map's spawn points.
 * @return                              Whether a timed refill skips the spawn point, so that the artifact its first
 *                                      roll placed is the only one it ever places.
 */
bool refillKeepsSpawnedArtifact(const MapData &mapData, const SpawnPoint &spawn);

/**
 * Keeps artifact-bearing corpses, locked treasure rolls and the artifacts that artifact spawn points placed and the
 * party left on the ground. With All Artifacts enabled, also keeps ground artifacts and releases artifacts from
 * discarded actors onto the ground.
 *
 * @param actors                        The map's monsters before the refill.
 * @param sprites                       The map's sprite objects before the refill.
 * @param artifactSpawns                What `refillArtifactSpawns` returned for the map.
 * @param[in,out] kept                  Artifacts the refill keeps.
 */
void collectRefillArtifacts(std::span<const Actor> actors, std::span<const SpriteObject> sprites,
                            std::span<const Vec3f> artifactSpawns, RefillArtifacts *kept);

/**
 * Collects retained corpses, spawned artifacts and All Artifacts loot from MM7 and MM8 map deltas, and the unique
 * items the map held.
 *
 * @param actors                        The map's monsters before the refill.
 * @param sprites                       The map's sprite objects before the refill.
 * @param chests                        The map's chests before the refill.
 * @param artifactSpawns                What `refillArtifactSpawns` returned for the map.
 * @return                              Artifacts the refill keeps.
 */
RefillArtifacts collectRefillArtifacts(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                       std::span<const Chest_MM7> chests, std::span<const Vec3f> artifactSpawns);

/**
 * Notes the artifacts, relics and special items an MM6 map held before a timed refill, while
 * `gameplay.fix_persistent_artifact_loot` is on.
 *
 * @param actors                        The map's monsters before the refill.
 * @param sprites                       The map's sprite objects before the refill.
 * @param chestSection                  Chest part of the map's delta before the refill.
 * @param[in,out] kept                  Artifacts the refill keeps.
 */
void collectMM6RefillUniqueItems(std::span<const Actor> actors, std::span<const SpriteObject> sprites,
                                 std::span<const std::uint8_t> chestSection, RefillArtifacts *kept);

/**
 * Empties the records of an MM6 map's refilled chests that hold an artifact, relic or special item the map didn't hold
 * before the refill.
 *
 * @param kept                          Artifacts that `collectMM6RefillUniqueItems` collected.
 * @param[in,out] respawnedSection      Chest part of the refilled map's delta.
 * @return                              Whether the part was well formed.
 */
bool dropTakenMM6ChestItems(const RefillArtifacts &kept, std::span<std::uint8_t> respawnedSection);

/**
 * Restores corpses and their saved loot to the refilled map. All Artifacts loot returns to its chest or the ground,
 * and so do spawned artifacts. An artifact, relic or special item that the refilled map places on its ground or in its
 * chests goes when the map didn't hold it before the refill, because the party took it.
 *
 * @param kept                          Artifacts that `collectRefillArtifacts` collected.
 */
void restoreRefillArtifacts(const RefillArtifacts &kept);

/**
 * @param actors                        A map's monster records.
 * @return                              The artifacts and relics those monsters and their corpses carry.
 */
std::set<ItemId> carriedArtifacts(std::span<const Actor_MM7> actors);

/**
 * @param actors                        A map's monsters.
 * @return                              The artifacts and relics those monsters and their corpses carry.
 */
std::set<ItemId> carriedArtifacts(std::span<const Actor> actors);

/**
 * Keeps one copy of every artifact or relic that the loaded map's monsters respawn carrying. After a timed refill a
 * monster keeps one only when a monster of the map carried it before the refill, so MM7's Dragon Caves red dragon
 * comes back without Hermes' Sandals once the party looted them. On a first visit a monster loses one that the title's
 * generated list already holds, and one it keeps goes onto that list.
 *
 * @param carriedBefore                 What `carriedArtifacts` returned for the map's records before a timed refill,
 *                                      or `std::nullopt` on a first visit.
 */
void settleRespawnedCarriedArtifacts(const std::optional<std::set<ItemId>> &carriedBefore);
