#include "MM8ArtifactCollection.h"

#include <algorithm>
#include <cassert>
#include <functional>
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
    if (generated[index])
        return true;
    if (!collectionMode)
        return false;
    assert(collection.initialized);
    return collection.collected[index];
}

bool ArtifactRecoveryState::empty() const {
    return std::ranges::none_of(held, std::identity()) && std::ranges::none_of(sold, std::identity());
}

void recordArtifactHeld(ArtifactRecoveryState *state, ItemId item) {
    assert(state);
    if (const int index = artifactCollectionIndex(item); index >= 0)
        state->held[index] = true;
}

void recordArtifactSale(ArtifactRecoveryState *state, ItemId item) {
    assert(state);
    if (const int index = artifactCollectionIndex(item); index >= 0)
        state->sold[index] = true;
}

} // namespace mm8
