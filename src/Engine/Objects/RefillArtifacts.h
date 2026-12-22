#pragma once

#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Objects/Item.h"
#include "Engine/Objects/SpriteObject.h"

class Actor;
struct Actor_MM7;
struct Chest_MM7;
struct SpriteObject_MM7;

/**
 * Artifacts and relics of a map that a timed refill keeps where they were.
 */
struct RefillArtifacts {
    std::vector<std::pair<int, Item>> chestItems; // Index of the chest and the item it held.
    std::vector<SpriteObject> groundItems; // Items on the ground, and the items of monsters and corpses where they stood.

    bool empty() const { return chestItems.empty() && groundItems.empty(); }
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
 * Adds the artifacts and relics of a map's monsters, corpses and ground items to `kept`. An item a monster holds goes
 * on the floor where the monster stands.
 *
 * @param actors                        The map's monsters before the refill.
 * @param sprites                       The map's sprite objects before the refill.
 * @param[in,out] kept                  Artifacts the refill keeps.
 */
void collectRefillArtifacts(std::span<const Actor> actors, std::span<const SpriteObject> sprites, RefillArtifacts *kept);

/**
 * MM7 and MM8 map deltas. Collects the artifacts and relics of a map's monsters, corpses, ground items and chests.
 *
 * @param actors                        The map's monsters before the refill.
 * @param sprites                       The map's sprite objects before the refill.
 * @param chests                        The map's chests before the refill.
 * @return                              Artifacts the refill keeps.
 */
RefillArtifacts collectRefillArtifacts(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                       std::span<const Chest_MM7> chests);

/**
 * Puts the kept artifacts back into the refilled map, each one the refilled map doesn't already hold. A chest item goes
 * into its chest, on its grid or else on a later page, and a ground item onto the ground.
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
