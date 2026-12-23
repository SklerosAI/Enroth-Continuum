#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/MM6/MM6ArtifactCollectionSection.h"
#include "Engine/MM6/MM6ChestSeedAndOwnership.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Party.h"

#include "Utility/AcceptanceRed.h"

namespace mm6 {

inline ArtifactCollection &artifactCollection() {
    static ArtifactCollection owner;
    return owner;
}

/**
 * Starts the ledger with the artifacts the party carries, in the backpacks, on the paperdolls and on the cursor. An
 * artifact left in a chest is marked when the party takes it.
 */
inline void initializeArtifactCollection() {
    ArtifactCollection &owner = artifactCollection();
    if (owner.initialized)
        return;
    owner.collected = scanPartyOwnedChestArtifacts(GameTitle::MM6, *pParty).value();
    owner.initialized = true;
}

/**
 * @return                              The artifacts the random artifact rolls skip besides the generated ones, with no
 *                                      cap of 13 on the generated ones, or `nullptr` outside an MM6 game. With the All
 *                                      Artifacts mod these are the collected ones. Without it they are the ones the
 *                                      party picked up, or all 30 once it picked up 13. Both modes also skip
 *                                      artifacts already placed in the world while the persistent loot fix is on.
 */
inline const std::array<std::uint8_t, 30> *collectedArtifactExclusion() {
    if (!engine || !pParty || engine->gameTitle() != GameTitle::MM6)
        return nullptr;
    static std::array<std::uint8_t, 30> excluded;
    if (mods::allArtifactsEnabled(engine->gameTitle())) {
        initializeArtifactCollection();
        excluded = artifactCollection().collected;
    } else {
        const ArtifactCollection &owner = artifactCollection();
        excluded = owner.initialized ? owner.collected : scanPartyOwnedChestArtifacts(GameTitle::MM6, *pParty).value();
        if (std::ranges::count(excluded, 1) >= 13)
            excluded.fill(1);
    }
    if (!acceptanceRed("mm6-reserve")) {
        if (engine->config->gameplay.FixPersistentArtifactLoot.value()) {
            for (int index = 0; index < excluded.size(); ++index)
                if (isPreplacedRandomArtifact(GameTitle::MM6, static_cast<ItemId>(400 + index)))
                    excluded[index] = 1;
        }
    }
    return &excluded;
}

/**
 * Marks an artifact picked up, with the All Artifacts mod on or off. Called when an item reaches the cursor or a
 * backpack.
 *
 * @param itemId                        Item the party just got.
 */
inline void recordArtifactAcquisition(ItemId itemId) {
    const int id = std::to_underlying(itemId);
    if (!engine || !pParty || engine->gameTitle() != GameTitle::MM6 || id < 400 || id > 429)
        return;
    initializeArtifactCollection();
    artifactCollection().collected[id - 400] = 1;
}

} // namespace mm6
