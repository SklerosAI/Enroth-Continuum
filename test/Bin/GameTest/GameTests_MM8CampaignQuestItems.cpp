#include <array>

#include "Testing/Game/GameTest.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8SeerTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Snapshots/MM8LiveItems.h"

static constexpr ItemId fireHeart = static_cast<ItemId>(606);
static constexpr QuestBit fireLostBit = static_cast<QuestBit>(205);

static void startCampaignQuestHero(EngineController &game) {
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

GAME_TEST(MM8CampaignQuestItems, SeerDoesNotReplaceADismissedRecruitsHeart) {
    // Dismissing the Heart's carrier let the party get a duplicate from the Seer.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    constexpr std::array<size_t, 2> members = {0, 11};
    constexpr size_t carrier = members[1];
    pack_test::setOrder(members, 0);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(carrier).inventory, fireHeart));
    pParty->_questBits.set(fireLostBit); // The party already carried the Heart out of its plane.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));

    auto active = tapes.custom([=] { return pParty->pCharacters.activeIndexForRoster(carrier).has_value(); });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(fireHeart); });
    auto lost = tapes.questBit(fireLostBit);
    auto gold = tapes.gold();
    auto answer = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(active.back(), false);
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();

    EXPECT_EQ(active, tape(true, false));
    EXPECT_EQ(answer.back(), seer_test::refused());
    EXPECT_EQ(copies, tape(1));
    EXPECT_EQ(lost, tape(true));
    EXPECT_EQ(gold.delta(), 0);
}

GAME_TEST(MM8CampaignQuestItems, SeerDoesNotReplaceAHeartLeftOnAnotherMap) {
    // The Seer gave away a second Heart even while the first lay where the party threw it.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, fireHeart));
    pParty->_questBits.set(fireLostBit); // The party already carried the Heart out of its plane.

    const MapId island = engine->_currentLoadedMapId;
    auto maps = tapes.map();
    auto ground = tapes.custom([=] {
        return engine->_currentLoadedMapId == island ? seer_test::droppedCopies(fireHeart) : -1;
    });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(fireHeart); });
    auto answer = tapes.custom([] { return current_npc_text; });
    auto lost = tapes.questBit(fireLostBit);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, fireHeart));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldOntoOpenGround(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();

    EXPECT_EQ(maps, tape(island, pMapTable->GetMapInfo("out02.odm")));
    EXPECT_EQ(ground, tape(0, 1, -1));
    EXPECT_EQ(copies, tape(1, 0));
    EXPECT_EQ(lost, tape(true));
    EXPECT_EQ(answer.back(), seer_test::refused());
}
