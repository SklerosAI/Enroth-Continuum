#pragma once

#include <array>
#include <span>

#include "Engine/Objects/ItemEnums.h"

struct Party;

namespace mm8 {

/** Port-owned collection history, independent of MM8's native generated/reserved bits. */
struct ArtifactCollectionState {
    bool initialized = false;
    std::array<bool, 43> collected = {};
    bool operator==(const ArtifactCollectionState &) const = default;
};

/** Port-owned history the Seer's artifact recovery reads, both indexed by `artifactCollectionIndex`. */
struct ArtifactRecoveryState {
    std::array<bool, 43> held = {};
    std::array<bool, 43> sold = {};
    bool empty() const;
    bool operator==(const ArtifactRecoveryState &) const = default;
};

/** MM8-Rel.exe 0x492370..0x4923D8 marks these unavailable at new-game initialization, before any of them exists. */
inline constexpr std::array<int, 12> nativeReservedArtifacts = {501, 502, 503, 504, 508, 509, 516, 519, 523, 539, 540, 541};

/** Native random-artifact pool only: IDs500..542. Fixed special rewards outside it are not added to this pool. */
int artifactCollectionIndex(ItemId item);

/** First opt-in adopts physically owned items, never generated flags or preview receipts. Later calls do nothing. */
void initializeArtifactCollection(ArtifactCollectionState *state, std::span<const ItemId> owned);

/** Monotonic acquisition history. The caller initializes first; losing or transferring an item does not clear it. */
bool recordArtifactAcquisition(ArtifactCollectionState *state, ItemId item);

/** Native mode uses generated bits. Collection mode also uses initialized collection history, without clearing either. */
bool artifactUnavailable(ItemId item, const std::array<bool, 43> &generated, const ArtifactCollectionState &collection, bool collectionMode);

void recordArtifactHeld(ArtifactRecoveryState *state, ItemId item);
void recordArtifactSale(ArtifactRecoveryState *state, ItemId item);

/** Runtime owned-item scan, including all retained characters, held cursor and durable storage. */
void initializeArtifactCollection(Party *party);

} // namespace mm8
