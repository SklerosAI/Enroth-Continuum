#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8SeerTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/mm7_data.h"
#include "Utility/Memory/Blob.h"

GAME_TEST(MM8SeerProfile, DISABLED_WriteProfile) {
    // A party that sold an artifact must reach an ordinary Save menu save that remembers the sale.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());
    seer_test::sellArtifact(game);
    saveClassProfile(game, true);
    const auto saved = journey_test::saved("save000.mm8");
    EXPECT_TRUE(saved->party().mm8ArtifactRecovery.sold[mm8::artifactCollectionIndex(seer_test::artifact)]);
    EXPECT_EQ(saved->party().mm8ArtifactRecovery, pParty->mm8ArtifactRecovery);
}

GAME_TEST(MM8SeerProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the save made after the sale, and the Seer still keeps the sold artifact.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(seer_test::carriedCopies(seer_test::artifact), 0);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_MISSES(text, seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
