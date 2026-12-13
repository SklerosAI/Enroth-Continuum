#include <array>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8FinalQuestTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"

namespace fq = final_quest_test;

GAME_TEST(MM8CasterAim, ActualBookProjectilesUseAllFiveOccupiedOffsetsAndTheRetainedFifthAfterReorder) {
    ASSERT_NO_FATAL_FAILURE(fq::begin(game));
    ASSERT_NO_FATAL_FAILURE(fq::subjects());
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        ASSERT_NO_FATAL_FAILURE(fq::aim(game, fq::order[slot], slot));
    }
    pack_test::setOrder(fq::reordered, 0);
    ASSERT_NO_FATAL_FAILURE(fq::aim(game, 49, 1));
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 49u);
}

GAME_TEST(MM8CauriRescue, RescueBeforeQuestRequestRelocatesTheActualNpcAndHerHouseRewardPreservesBuiltinHonorarySources) {
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(fq::begin(game, fixed));
        ASSERT_NO_FATAL_FAILURE(fq::subjects());
        ASSERT_NO_FATAL_FAILURE(fq::builtinHonorarySubjects());
        ASSERT_NO_FATAL_FAILURE(fq::rescue(game, fixed, false)); // No scroll: native refusal consumes nothing.
        ASSERT_NO_FATAL_FAILURE(fq::rescue(game, fixed)); // Supplied native scroll is an explicit acquisition fixture.
        if (fixed) {
            // Closing the rescue conversation must not strand the existing initial topic at the relocated house.
            ASSERT_NO_FATAL_FAILURE(fq::cauriHouse(game, 52));
            ASSERT_NO_FATAL_FAILURE(fq::pressTopic(game, DIALOGUE_SCRIPTED_LINE_2));
            EXPECT_EQ(current_npc_text, pNPCTopics[29].pText); // Rescued response, rather than requesting rescue again.
            const auto xp = quest_repairs_test::experience(*pParty);
            ASSERT_NO_FATAL_FAILURE(fq::pressTopic(game, DIALOGUE_SCRIPTED_LINE_3));
            EXPECT_EQ(current_npc_text, pNPCTopics[919].pText);
            EXPECT_EQ(quest_repairs_test::experience(*pParty), xp);
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{10, std::nullopt}));
        }
        ASSERT_NO_FATAL_FAILURE(fq::initialReward(game, fixed));
        ASSERT_NO_FATAL_FAILURE(fq::repeatCauri(game));
    }
}

GAME_TEST(MM8DysonRecruitment, ActualDoorRequiresTheExactFixedStoryAndLaterQuestGatesThenJoinsTheRetainedNativeRecordOnce) {
    for (bool fixed : {false, true}) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(fq::begin(game, true, fixed));
        // Both later flags are original native IDs. GF additionally requires either prior story branch, then BOTH.
        for (const auto gates : {std::array{false, false, true, true}, std::array{true, false, false, true},
                                  std::array{true, false, true, false}, std::array{true, false, false, false},
                                  std::array{false, true, true, true}, std::array{true, false, true, true}}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(fmt::format("{} {} {} {}", gates[0], gates[1], gates[2], gates[3]));
            game.goToGame();
            fq::dysonPrerequisites(gates[0], gates[2], gates[3], gates[1]);
            const auto owned = ore_test::ownedItems(*pParty);
            const auto before = pParty->pCharacters.rosterAt(34);
            const int gold = pParty->GetGold();
            const bool expected = fixed ? (gates[0] || gates[1]) && gates[2] && gates[3] : gates[2] || gates[3];
            ASSERT_NO_FATAL_FAILURE(fq::dysonOffer(game, expected));
            EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(434)]);
            EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(34));
            EXPECT_EQ(pParty->pCharacters.rosterAt(34).health, before.health);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            EXPECT_EQ(pParty->GetGold(), gold);
        }
        ASSERT_NO_FATAL_FAILURE(fq::joinDyson(game));
        const auto owned = ore_test::ownedItems(*pParty);
        const int gold = pParty->GetGold();
        ASSERT_NO_FATAL_FAILURE(fq::dysonDoor(game, false)); // Hired native resident is absent; no second recruit button.
        EXPECT_EQ(pParty->pCharacters.size(), 2u);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
}

GAME_TEST(MM8FinalQuest, DISABLED_NativeNpcCapture) {
    const char *path = std::getenv("ENROTH_MM8_FINAL_QUEST_CAPTURE");
    if (!path)
        GTEST_SKIP() << "ENROTH_MM8_FINAL_QUEST_CAPTURE is not set";
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::string stem = std::string(path).substr(0, std::string(path).size() - 4);
    ASSERT_NO_FATAL_FAILURE(fq::begin(game));
    ASSERT_NO_FATAL_FAILURE(fq::subjects());
    ASSERT_NO_FATAL_FAILURE(fq::builtinHonorarySubjects());
    ASSERT_NO_FATAL_FAILURE(fq::rescue(game, true));
    ASSERT_NO_FATAL_FAILURE(fq::cauriHouse(game, 52));
    ASSERT_NO_FATAL_FAILURE(fq::pressTopic(game, DIALOGUE_SCRIPTED_LINE_2));
    writeOffscreenCapture((stem + "-rescued.png").c_str(), drawOffscreenGameFrame(game, true));
    ASSERT_NO_FATAL_FAILURE(fq::initialReward(game, true));
    writeOffscreenCapture((stem + "-promotion.png").c_str(), drawOffscreenGameFrame(game, true));
    game.goToGame();
    constexpr std::array<size_t, 4> vacancy = {0, 7, 11, 28};
    pack_test::setOrder(vacancy, 0); // Declared vacancy, not a dismissal claim.
    fq::dysonPrerequisites(true);
    ASSERT_NO_FATAL_FAILURE(fq::dysonOffer(game, true));
    ASSERT_NO_FATAL_FAILURE(fq::pressTopic(game, DIALOGUE_SCRIPTED_LINE_4));
    writeOffscreenCapture((stem + "-dyson.png").c_str(), drawOffscreenGameFrame(game, true));
}
