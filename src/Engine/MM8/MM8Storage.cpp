#include "MM8Storage.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Utility/Exception.h"

namespace mm8 {

void validateStorageItems(std::span<const MM8ItemRecord> items) {
    if (items.size() > maximumStorageItems)
        throw Exception("MM8 item storage exceeds its bounded physical item count");
    for (const auto &item : items) {
        const auto number = item.rawDword(MM8ItemDword::NUMBER);
        if (number < 1 || number > 802)
            throw Exception("MM8 item storage requires concrete native items");
    }
}

void initializeArtifactCollection(Party *party) {
    if (!party || party->pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("MM8 artifact collection needs a matching retained party");
    if (party->mm8ArtifactCollection.initialized)
        return;
    std::vector<ItemId> owned;
    for (const auto &character : party->pCharacters.roster())
        for (InventoryConstEntry entry : character.inventory.entries())
            owned.push_back(entry->itemId);
    owned.push_back(party->pPickedItem.itemId);
    for (const auto &item : party->mm8Storage)
        owned.push_back(static_cast<ItemId>(item.rawDword(MM8ItemDword::NUMBER)));
    initializeArtifactCollection(&party->mm8ArtifactCollection, owned);
}

static bool currentStorage(Party *party, uint64_t session, uint64_t revision) {
    return party && party == pParty && engine && engine->gameTitle() == GameTitle::MM8 &&
        party->pCharacters.gameTitle() == GameTitle::MM8 && mods::storageEnabled(GameTitle::MM8) &&
        session == mm8SessionBackingGeneration() && revision == party->mm8StorageRevision &&
        revision != std::numeric_limits<uint64_t>::max();
}

bool depositHeldStorageItem(Party *party, uint64_t session, uint64_t revision) {
    if (!currentStorage(party, session, revision) || party->pPickedItem.itemId == ITEM_NULL ||
        party->mm8Storage.size() >= maximumStorageItems)
        return false;
    const auto item = captureMM8ItemFields(party->pPickedItem, liveItemDefinition(party->pPickedItem.itemId));
    auto next = party->mm8Storage;
    next.push_back(item);
    validateStorageItems(next);
    if (mods::allArtifactsEnabled(GameTitle::MM8) || party->mm8ArtifactCollection.initialized)
        initializeArtifactCollection(party);
    // Every allocation and record check precedes transfer from the cursor.
    (void)party->takeHoldingItem();
    party->mm8Storage.swap(next);
    ++party->mm8StorageRevision;
    return true;
}

bool withdrawStorageItem(Party *party, size_t index, uint64_t session, uint64_t revision) {
    if (!currentStorage(party, session, revision) || index >= party->mm8Storage.size() ||
        party->pPickedItem.itemId != ITEM_NULL || !party->hasActiveCharacter() || !party->activeCharacter().CanAct())
        return false;
    Item item;
    const auto &record = party->mm8Storage[index];
    applyMM8ItemFields(record, liveItemDefinition(static_cast<ItemId>(record.rawDword(MM8ItemDword::NUMBER))), &item);
    auto inventory = party->activeCharacter().inventory;
    if (!inventory.add(item))
        return false;
    auto next = party->mm8Storage;
    next.erase(next.begin() + index);
    if (mods::allArtifactsEnabled(GameTitle::MM8) || party->mm8ArtifactCollection.initialized)
        initializeArtifactCollection(party);
    party->activeCharacter().inventory = std::move(inventory);
    party->mm8Storage.swap(next);
    ++party->mm8StorageRevision;
    return true;
}

} // namespace mm8
