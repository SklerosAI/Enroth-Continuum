#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8SeerTestHelpers.h"

#include "Engine/Party.h"
#include "Engine/mm7_data.h"

static constexpr ItemId questItem = static_cast<ItemId>(617);
static constexpr HouseId questHouse = static_cast<HouseId>(173);
static constexpr int questGiver = 1;

GAME_TEST(MM8Seer, ReturnsALostQuestItemOnce) {
    // The Seer gives a lost quest item back, and a party that holds it again gets no second copy.
    createClassProfileHero(game);
    seer_test::visitSeer(game); // Ravenshore's first-arrival script clears the delivery's quest bit.
    pack_test::enterOutdoorHouse(game, "out01.odm", questHouse);
    journey_test::resident(game, questGiver);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2); // The second press hands the quest item over.
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(212)]);
    seer_test::pickUp(game, questItem);
    seer_test::throwHeldIntoTheSea(game);
    ASSERT_EQ(seer_test::carriedCopies(questItem), 0);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(questItem); });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Back to the topics, which pockets the held item.
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_CONTAINS(text, seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL, questItem, ITEM_NULL));
    EXPECT_EQ(copies, tape(0, 1));
}

GAME_TEST(MM8Seer, ReturnsAnArtifactLostAtSea) {
    // An artifact that a loot roll made and that the party then threw into the sea comes back from the Seer.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());
    seer_test::pickUp(game, seer_test::artifact);
    seer_test::throwHeldIntoTheSea(game);
    ASSERT_EQ(seer_test::carriedCopies(seer_test::artifact), 0);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(seer_test::artifact); });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL, seer_test::artifact));
    EXPECT_EQ(copies, tape(0, 1));
}

GAME_TEST(MM8Seer, KeepsAnArtifactLeftOnAnotherMap) {
    // An artifact lying on the ground of a map the party left is not lost, so the Seer doesn't make another one.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());
    pack_test::enterOutdoorHouse(game, "out01.odm", seer_test::weaponShop); // Stands the party on the town's street.
    seer_test::pickUp(game, seer_test::artifact);
    seer_test::throwHeldOntoTheGround(game);
    seer_test::visitSeer(game);

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    seer_test::askSeer(game);
    test.stopTaping();
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(seer_test::carriedCopies(seer_test::artifact), 0);
}

GAME_TEST(MM8Seer, KeepsASoldArtifact) {
    // An artifact sold to a shop never comes back from the Seer, so selling it and asking again can't make gold.
    createClassProfileHero(game);
    ASSERT_TRUE(seer_test::giveArtifact());

    auto gold = tapes.gold();
    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(seer_test::artifact); });
    test.startTaping();
    seer_test::sellArtifact(game);
    seer_test::visitSeer(game);
    seer_test::askSeer(game);
    test.stopTaping();
    ASSERT_EQ(gold.size(), 2);
    EXPECT_GT(gold.back(), gold.front());
    EXPECT_EQ(text.back(), seer_test::refused());
    EXPECT_MISSES(text, seer_test::recovered());
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(copies, tape(1, 0));
}
