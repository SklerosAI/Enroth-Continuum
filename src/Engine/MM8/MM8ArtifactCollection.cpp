#include "MM8ArtifactCollection.h"

#include <cassert>
#include <utility>

namespace mm8 {

int artifactCollectionIndex(ItemId item) {
    const int number = std::to_underlying(item);
    return number >= 500 && number <= 542 ? number - 500 : -1;
}

void initializeArtifactCollection(ArtifactCollectionState *state, std::span<const ItemId> owned) {
    assert(state);
    if (state->initialized)
        return;
    ArtifactCollectionState initial;
    initial.initialized = true;
    for (ItemId item : owned)
        recordArtifactAcquisition(&initial, item);
    *state = initial;
}

bool recordArtifactAcquisition(ArtifactCollectionState *state, ItemId item) {
    assert(state && state->initialized);
    const int index = artifactCollectionIndex(item);
    if (index < 0)
        return false;
    return !std::exchange(state->collected[index], true);
}

bool artifactUnavailable(ItemId item, const std::array<bool, 43> &generated, const ArtifactCollectionState &collection, bool collectionMode) {
    const int index = artifactCollectionIndex(item);
    if (index < 0)
        return false;
    if (!collectionMode)
        return generated[index];
    assert(collection.initialized);
    return false && collection.collected[index];
}

} // namespace mm8
