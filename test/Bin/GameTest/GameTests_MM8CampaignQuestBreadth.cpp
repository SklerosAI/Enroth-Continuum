#include <array>
#include <vector>

#include "MM8CampaignActionLedger.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "Testing/Game/GameTest.h"

namespace quest250 {
struct Quest {
    const char *name;
    const char *map;
    int house, door, npc, slot, offer, handin, item, price, xp, active, complete, award, next;
    bool consumed;
    int objective;  // Explicit prior-objective fixture, distinct from native offer/reward.
};
constexpr std::array quests = {
    Quest{"antidote", "out01.odm", 229, 21, 79, 0, 177, 178, 616, 2000, 7500, 109, 110, 59, 0, true, 0},
    Quest{"idol", "out01.odm", 224, 11, 89, 0, 182, 183, 630, 2000, 7500, 111, 112, 51, 0, true, 0},
    Quest{"Eclipse", "out02.odm", 271, 65, 98, 0, 193, 194, 516, 2000, 25000, 127, 128, 55, 703, false, 0},
    Quest{"dire wolf pelt", "out02.odm", 283, 461, 91, 1, 0, 185, 633, 250, 0, 0, 0, 0, 185, true, 0},
    Quest{"Naga Hide", "out02.odm", 267, 57, 122, 1, 0, 192, 632, 500, 0, 0, 0, 0, 192, true, 0},
    Quest{"royal wasp jelly", "out04.odm", 339, 27, 219, 2, 0, 197, 635, 1000, 0, 0, 0, 0, 197, true, 0},
    Quest{"ogre ear", "out03.odm", 327, 73, 123, 1, 0, 199, 653, 500, 0, 0, 0, 0, 199, true, 0},
    Quest{"wasp stingers", "out03.odm", 328, 79, 163, 1, 0, 205, 654, 500, 0, 0, 0, 0, 205, true, 0},
    Quest{"wolf extermination", "out02.odm", 283, 461, 91, 0, 184, 186, 0, 2500, 7500, 139, 140, 60, 0, false, 140},
    Quest{"ogre extermination", "out03.odm", 327, 73, 123, 0, 198, 198, 0, 5000, 10000, 129, 130, 53, 200, false, 130},
};
inline std::vector<uint64_t> xp() {
    std::vector<uint64_t> values;
    for (const Character &member : pParty->pCharacters)
        values.push_back(member.experience);
    return values;
}
inline int topicAt(const Quest &q) {
    const NPCData &npc = pNPCStats->pNPCData[q.npc];
    switch (q.slot) {
        case 0:
            return npc.dialogue_1_evt_id;
        case 1:
            return npc.dialogue_2_evt_id;
        default:
            return npc.dialogue_3_evt_id;
    }
}
inline DialogueId option(const Quest &q) {
    return static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + q.slot);
}
inline bool shown(const Quest &q) {
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [&](const GUIButton *b) { return b->msg_param == std::to_underlying(option(q)); });
}
inline void load(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::requireOrdinaryWorld());
}
inline void open(EngineController &game, const Quest &q) {
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, q.map, static_cast<HouseId>(q.house), q.door));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, q.npc));
}
inline void prepare(EngineController &game, const Quest &q, bool success) {
    if (q.item)
        ASSERT_EQ(dungeon_journey_test::count(static_cast<ItemId>(q.item)), 0);
    if (q.active)
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(q.active)]);
    if (q.complete)
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(q.complete)]);
    ASSERT_NO_FATAL_FAILURE(open(game, q));
    if (q.offer) {
        ASSERT_EQ(topicAt(q), q.offer);
        const auto before = xp();
        const auto gold = pParty->GetGold();
        journey_test::topic(game, option(q));
        EXPECT_EQ(xp(), before);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(q.active)]);
        EXPECT_EQ(topicAt(q), q.handin);
    }
    if (!success)
        return;
    journey_test::closeToGame(game);
    game.runGameRoutine([&] {
        // Declared role prerequisites: source item/objective state. NO acquisition credit.
        if (q.item) {
            ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(q.item)));
        }
        if (q.objective)
            pParty->_questBits[static_cast<QuestBit>(q.objective)] = true;
    });
    ASSERT_NO_FATAL_FAILURE(open(game, q));
}
inline void expectStable(const std::vector<uint64_t> &before, int gold) {
    EXPECT_EQ(xp(), before);
    EXPECT_EQ(pParty->GetGold(), gold);
}
inline void exercise(EngineController &game, int family, int mode, int ledger) {
    const Quest &q = quests[family];
    SCOPED_TRACE(q.name);
    ASSERT_NO_FATAL_FAILURE(load(game));
    ASSERT_NO_FATAL_FAILURE(prepare(game, q, mode != 1));
    const auto before = xp();
    const auto gold = pParty->GetGold();
    if (mode == 1) {
        if (q.objective && q.offer != q.handin) {
            EXPECT_FALSE(shown(q));
        } else {
            ASSERT_TRUE(shown(q));
            journey_test::topic(game, option(q));
        }
        EXPECT_EQ(topicAt(q), q.handin);
        ASSERT_NO_FATAL_FAILURE(expectStable(before, gold));
        if (q.complete)
            EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(q.complete)]);
        if (q.item)
            EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(q.item)), 0);
    } else {
        ASSERT_TRUE(shown(q));
        journey_test::topic(game, option(q));
        auto rewarded = before;
        for (auto &v : rewarded)
            v += q.xp;
        EXPECT_EQ(xp(), rewarded);
        EXPECT_EQ(pParty->GetGold(), gold + q.price);
        EXPECT_EQ(topicAt(q), q.next);
        if (q.active)
            EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(q.active)]);
        if (q.complete)
            EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(q.complete)]);
        if (q.award)
            for (const Character &member : pParty->pCharacters)
                EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(q.award)]);
        if (q.item)
            EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(q.item)), q.consumed ? 0 : 1);
        if (mode == 2) {
            ASSERT_NO_FATAL_FAILURE(open(game, q));
            if (q.next == q.handin) {
                ASSERT_TRUE(shown(q));
                journey_test::topic(game, option(q));
            } else {
                EXPECT_NE(topicAt(q), q.handin);
            }  // Native replaced/retired reward cannot be selected.
            ASSERT_NO_FATAL_FAILURE(expectStable(rewarded, gold + q.price));
            if (q.item)
                EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(q.item)), q.consumed ? 0 : 1);
        }
    }
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, fmt::format("quest250-{}", ledger)));
    if (!::testing::Test::HasFailure())
        campaign250::record(ledger, fmt::format("Native {} {}", q.name, mode == 1 ? "refusal" : mode == 2 ? "revisit" : "reward"));
}
}  // namespace quest250

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_AntidoteReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 0, 0, 52));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_AntidoteMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 0, 1, 53));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_AntidoteRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 0, 2, 54));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_IdolReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 1, 0, 55));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_IdolMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 1, 1, 56));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_IdolRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 1, 2, 57));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_EclipseReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 2, 0, 58));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_EclipseMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 2, 1, 59));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_EclipseRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 2, 2, 60));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_PeltReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 3, 0, 61));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_PeltMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 3, 1, 62));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_PeltRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 3, 2, 63));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_NagaHideReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 4, 0, 64));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_NagaHideMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 4, 1, 65));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_NagaHideRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 4, 2, 66));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspJellyReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 5, 0, 67));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspJellyMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 5, 1, 68));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspJellyRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 5, 2, 69));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_OgreEarReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 6, 0, 70));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_OgreEarMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 6, 1, 71));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_OgreEarRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 6, 2, 72));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspStingerReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 7, 0, 73));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspStingerMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 7, 1, 74));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WaspStingerRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 7, 2, 75));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WolfExterminationReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 8, 0, 76));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WolfExterminationMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 8, 1, 77));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_WolfExterminationRevisit) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 8, 2, 78));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_OgreExterminationReward) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 9, 0, 79));
}

GAME_TEST(MM8CampaignQuestBreadth, DISABLED_OgreExterminationMissingPrerequisite) {
    ASSERT_NO_FATAL_FAILURE(quest250::exercise(game, 9, 1, 80));
}
