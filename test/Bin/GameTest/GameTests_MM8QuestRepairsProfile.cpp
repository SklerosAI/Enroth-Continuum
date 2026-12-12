#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8QuestRepairsTestHelpers.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8SessionHeader.h"

namespace qr = quest_repairs_test;

namespace {
void expectPacket(const MM8StagedSession &saved) {
    EXPECT_EQ(saved.header().mapName(), "d07.blv");
    ASSERT_TRUE(saved.indoors());
    ASSERT_NE(saved.indoorDelta(), nullptr);
    bool earnedGuard = false;
    for (const auto &actor : saved.indoorDelta()->actors)
        earnedGuard |= actor.group == 8 && actor.hp > 0 && (actor.attributes & 0x80000) != 0 &&
                       actor.aiState != std::to_underlying(Removed) && actor.aiState != std::to_underlying(Disabled);
    EXPECT_TRUE(earnedGuard);
    ASSERT_EQ(saved.party().pCharacters.size(), 5);
    for (const auto &heart : qr::hearts) {
        EXPECT_TRUE(saved.party()._questBits[static_cast<QuestBit>(heart.claimed)]);
        EXPECT_TRUE(saved.party()._questBits[static_cast<QuestBit>(heart.complete)]);
        EXPECT_EQ(ore_test::countItem(saved.party(), static_cast<ItemId>(heart.item)), 1);
    }
    ASSERT_GT(saved.npcs().records.size(), 65);
    EXPECT_EQ(saved.npcs().records[65].house, static_cast<HouseId>(175));
    EXPECT_EQ(saved.npcs().records[65].dialogue_1_evt_id, 116u);
}
void repeatHeartDepartures(EngineController &game) {
    const auto xp = qr::experience(*pParty);
    const auto inactive = pParty->pCharacters.rosterAt(3).experience;
    const auto owned = ore_test::ownedItems(*pParty);
    for (const auto &heart : qr::hearts) {
        ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
        for (const auto &object : pSpriteObjects)
            EXPECT_FALSE(object.uObjectDescID && object.containing_item.itemId == static_cast<ItemId>(heart.item));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, true));
        ASSERT_NO_FATAL_FAILURE(qr::expectExperience(xp, 0));
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(3).experience, inactive);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
}
} // namespace

GAME_TEST(MM8QuestRepairsProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(qr::recipientFixture());
    const auto before = qr::experience(*pParty);
    const auto inactive = pParty->pCharacters.rosterAt(3).experience;
    for (size_t i = 0; i < qr::hearts.size(); ++i) {
        ASSERT_NO_FATAL_FAILURE(qr::takeHeart(game, qr::hearts[i]));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectHeart(qr::hearts[i], true));
        ASSERT_NO_FATAL_FAILURE(qr::expectExperience(before, (i + 1) * 100000));
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(3).experience, inactive);
    ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
    ASSERT_NO_FATAL_FAILURE(qr::hitGuard(game));
    const auto owned = ore_test::ownedItems(*pParty);
    const auto xp = qr::experience(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved));
    EXPECT_EQ(ore_test::ownedItems(saved->party()), owned);
    EXPECT_EQ(qr::experience(saved->party()), xp);
}

GAME_TEST(MM8QuestRepairsProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    qr::policies(true, true, true);
    engine->config->debug.NoDamage.setValue(true); // Encounter isolation across the fresh pre-event checkpoint.
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(qr::expectGuard(true));
    ASSERT_NO_FATAL_FAILURE(qr::observeGuardAI(game, true));
    ASSERT_NO_FATAL_FAILURE(repeatHeartDepartures(game));
    ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
    ASSERT_NO_FATAL_FAILURE(qr::expectGuard(true));
    const auto owned = ore_test::ownedItems(*pParty);
    const auto xp = qr::experience(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*next));
    EXPECT_EQ(ore_test::ownedItems(next->party()), owned);
    EXPECT_EQ(qr::experience(next->party()), xp);
}

GAME_TEST(MM8QuestRepairsProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    qr::policies(true, true, true);
    engine->config->debug.NoDamage.setValue(true);
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(qr::expectGuard(true));
    ASSERT_NO_FATAL_FAILURE(repeatHeartDepartures(game));
    ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
    ASSERT_NO_FATAL_FAILURE(qr::expectGuard(true));
    ASSERT_NO_FATAL_FAILURE(qr::observeGuardAI(game, true));
}
