#include <array>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8ArtifactCollection.h"

UNIT_TEST(MM8ArtifactCollection, NativePoolBoundariesAndFirstOwnershipAdoptionDoNotInferGeneratedCollection) {
    EXPECT_EQ(mm8::artifactCollectionIndex(ITEM_NULL), -1);
    EXPECT_EQ(mm8::artifactCollectionIndex(static_cast<ItemId>(499)), -1);
    EXPECT_EQ(mm8::artifactCollectionIndex(static_cast<ItemId>(500)), 0);
    EXPECT_EQ(mm8::artifactCollectionIndex(static_cast<ItemId>(542)), 42);
    EXPECT_EQ(mm8::artifactCollectionIndex(static_cast<ItemId>(543)), -1);
    mm8::ArtifactCollectionState state;
    const std::array<ItemId, 5> owned = {static_cast<ItemId>(499), static_cast<ItemId>(500),
        static_cast<ItemId>(500), static_cast<ItemId>(542), static_cast<ItemId>(543)};
    mm8::initializeArtifactCollection(&state, owned);
    ASSERT_TRUE(state.initialized);
    for (int index = 0; index < 43; ++index)
        EXPECT_EQ(state.collected[index], index == 0 || index == 42);
    const auto adopted = state;
    mm8::initializeArtifactCollection(&state, std::array<ItemId, 1>{static_cast<ItemId>(501)});
    EXPECT_EQ(state, adopted); // A later ownership scan cannot overwrite history or masquerade as acquisition.
}

UNIT_TEST(MM8ArtifactCollection, AcquisitionIsMonotonicIdempotentAndIndependentOfTheActiveGenerationPolicy) {
    mm8::ArtifactCollectionState state;
    mm8::initializeArtifactCollection(&state, {});
    EXPECT_FALSE(mm8::recordArtifactAcquisition(&state, ITEM_NULL));
    EXPECT_FALSE(mm8::recordArtifactAcquisition(&state, static_cast<ItemId>(543)));
    std::array<bool, 43> generated = {};
    generated[0] = true; // A generated artifact is unavailable in both modes, collected or not.
    EXPECT_TRUE(mm8::artifactUnavailable(static_cast<ItemId>(500), generated, state, false));
    EXPECT_TRUE(mm8::artifactUnavailable(static_cast<ItemId>(500), generated, state, true));
    EXPECT_TRUE(mm8::recordArtifactAcquisition(&state, static_cast<ItemId>(500)));
    EXPECT_FALSE(mm8::recordArtifactAcquisition(&state, static_cast<ItemId>(500)));
    EXPECT_TRUE(mm8::artifactUnavailable(static_cast<ItemId>(500), generated, state, true));
    EXPECT_TRUE(mm8::recordArtifactAcquisition(&state, static_cast<ItemId>(542))); // Acquisitions while disabled still count.
    EXPECT_FALSE(mm8::artifactUnavailable(static_cast<ItemId>(542), generated, state, false));
    EXPECT_TRUE(mm8::artifactUnavailable(static_cast<ItemId>(542), generated, state, true));
    for (int index = 1; index < 42; ++index)
        EXPECT_FALSE(state.collected[index]);
    EXPECT_TRUE(generated[0]);
    EXPECT_FALSE(generated[42]);
}

UNIT_TEST(MM8ArtifactCollection, Entire43ItemPoolUsesTheSelectedLedgerWithoutMutatingEitherOwner) {
    std::array<bool, 43> generated = {};
    mm8::ArtifactCollectionState state;
    mm8::initializeArtifactCollection(&state, {});
    for (int index = 0; index < 43; ++index) {
        generated[index] = index % 2 == 0;
        if (index % 3 == 0)
            mm8::recordArtifactAcquisition(&state, static_cast<ItemId>(500 + index));
    }
    const auto original = state;
    const auto originalGenerated = generated;
    for (int index = 0; index < 43; ++index) {
        const ItemId item = static_cast<ItemId>(500 + index);
        EXPECT_EQ(mm8::artifactUnavailable(item, generated, state, false), index % 2 == 0);
        EXPECT_EQ(mm8::artifactUnavailable(item, generated, state, true), index % 2 == 0 || index % 3 == 0);
    }
    EXPECT_FALSE(mm8::artifactUnavailable(static_cast<ItemId>(543), generated, state, true));
    EXPECT_EQ(state, original);
    EXPECT_EQ(generated, originalGenerated);
}
