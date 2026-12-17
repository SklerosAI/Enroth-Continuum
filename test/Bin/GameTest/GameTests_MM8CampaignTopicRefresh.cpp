#include <algorithm>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "Testing/Game/GameTest.h"

namespace {
bool wolfRewardShown() {
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [](const GUIButton *button) {
               return button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
           });
}
void wolfRoom(EngineController &game) {
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out02.odm", static_cast<HouseId>(283), 461));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 91));
}
std::vector<uint64_t> wolfExperience() {
    std::vector<uint64_t> result;
    for (const Character &member : pParty->pCharacters)
        result.push_back(member.experience);
    return result;
}
}  // namespace

GAME_TEST(MM8CampaignTopics, ChangedHouseTopicCannotReuseHiddenRewardButton) {
    journey_test::createJourneyHero(game);  // Exactly one real creation; no owner/profile dependency.
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(139)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(140)]);
    ASSERT_EQ(dungeon_journey_test::count(static_cast<ItemId>(633)), 0);
    ASSERT_NO_FATAL_FAILURE(wolfRoom(game));
    ASSERT_EQ(pNPCStats->pNPCData[91].dialogue_1_evt_id, 184);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption && candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const Recti oldRect = (*button)->rect;  // Value only: native dispatch may delete the button.
    const auto before = wolfExperience();
    const auto gold = pParty->GetGold();
    for (const Character &member : pParty->pCharacters)
        ASSERT_FALSE(member._achievedAwardsBits[static_cast<AwardId>(60)]);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);  // Actual native184 publishes topic186.
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(139)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(140)]);
    ASSERT_EQ(pNPCStats->pNPCData[91].dialogue_1_evt_id, 186);
    // Use ordinary input at the OLD offer's coordinates even if the correct menu has removed it.
    // Old code still owns a slot0 button and unconditionally executes186's reward tail.
    // Correct code may hit the repeatable pelt topic here; no pelt exists, so it cannot pay either.
    game.pressAndReleaseButton(BUTTON_LEFT, {oldRect.x + oldRect.w / 2, oldRect.y + oldRect.h / 2});
    game.tick();
    EXPECT_EQ(wolfExperience(), before);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(139)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(140)]);
    EXPECT_EQ(pNPCStats->pNPCData[91].dialogue_1_evt_id, 186);
    for (const Character &member : pParty->pCharacters)
        EXPECT_FALSE(member._achievedAwardsBits[static_cast<AwardId>(60)]);
    EXPECT_FALSE(wolfRewardShown());
    ASSERT_NO_FATAL_FAILURE(wolfRoom(game));  // Independent fresh native menu must also hide186.
    EXPECT_FALSE(wolfRewardShown());
    EXPECT_EQ(wolfExperience(), before);
    EXPECT_EQ(pParty->GetGold(), gold);
    journey_test::closeToGame(game);
    game.runGameRoutine([] {
        // Separate positive-control prior-objective fixture; no extermination/acquisition credit.
        pParty->_questBits[static_cast<QuestBit>(140)] = true;
    });
    ASSERT_NO_FATAL_FAILURE(wolfRoom(game));
    ASSERT_TRUE(wolfRewardShown());
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    auto expected = before;
    for (auto &value : expected)
        value += 7500;
    EXPECT_EQ(wolfExperience(), expected);
    EXPECT_EQ(pParty->GetGold(), gold + 2500);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(139)]);
    EXPECT_EQ(pNPCStats->pNPCData[91].dialogue_1_evt_id, 0);
    for (const Character &member : pParty->pCharacters)
        EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(60)]);
    journey_test::closeToGame(game);
}
