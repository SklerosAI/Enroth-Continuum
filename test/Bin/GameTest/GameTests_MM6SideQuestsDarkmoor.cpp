#include <cstdint>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"

#include "MM6SideQuests.h"

using Ids = std::vector<int>;

static constexpr int kAvinrilSmythers = 32;
static constexpr int kTerryRos = 330;

GAME_TEST(MM6SideQuestsDarkmoor, SnerglesAxe) {
    // Avinril Smythers at The Haunt in the Mire of the Damned rewards the party for Snergle's axe and then offers to
    // teach axe fighting. Fixture: the axe, found in Snergle's Caverns.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({27, 124}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(37); });
    auto axeTape = tapes.hasItem(static_cast<ItemId>(498));
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kAvinrilSmythers)[0]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc3.odm", 10, kAvinrilSmythers, 290);
    askMM6SideQuestNpc(game, "outc3.odm", 10, kAvinrilSmythers, 291); // Without the axe.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(498));
    game.tick();
    askMM6SideQuestNpc(game, "outc3.odm", 10, kAvinrilSmythers, 291);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{124}, Ids{27}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(axeTape, tape(false, true)); // The party keeps the axe.
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(20000));
    EXPECT_EQ(reputationTape, tape(0, 100));
    EXPECT_EQ(topicTape, tape(290u, 291u, 207u));
}

GAME_TEST(MM6SideQuestsDarkmoor, BookOfLiches) {
    // Terry Ros in Darkmoor pays for destroying the Book of Liches in Castle Darkmoor and leaves town. Fixtures: the
    // castle has no monsters, and the party teleports from its door to the book.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({9, 204}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(60); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto terryTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kTerryRos].house), mm6SideQuestTopics(kTerryRos)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc3.odm", 68, kTerryRos, 122);
    askMM6SideQuestNpc(game, "outc3.odm", 68, kTerryRos, 123); // The book still exists.
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outc3.odm", 91, "cd2.blv");
    useMM6SideQuestIndoorEvent(game, 34); // The podium with the book.
    askMM6SideQuestNpc(game, "outc3.odm", 68, kTerryRos, 123);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{204}, Ids{9, 204}, Ids{9}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(5000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(50000));
    EXPECT_EQ(reputationTape, tape(0, 100));
    EXPECT_EQ(terryTape, tape(std::pair(352, 122u), std::pair(352, 123u), std::pair(0, 0u)));
}
