#include <cstdint>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"

#include "MM6SideQuests.h"

static void waitUntilHour(EngineController &game, int hour) {
    // The party stands still while game time passes, a frame is 3 game seconds.
    for (int frame = 0; frame < 28800 && pParty->GetPlayingTime().toCivilTime().hour != hour; ++frame)
        game.tick();
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().hour, hour);
}

using Ids = std::vector<int>;

static constexpr int kTownHall = 28;
static constexpr int kJanice = 291;
static constexpr int kFrankFairchild = 3;
static constexpr int kSharry = 193;
static constexpr ItemId kGuildKey = static_cast<ItemId>(560);
static constexpr int kHejazMawsil = 288;
static constexpr ItemId kCobraEgg = static_cast<ItemId>(474);

GAME_TEST(MM6SideQuestsNewSorpigal, ChimeOfHarmony) {
    // Janice at the New Sorpigal Town Hall pays for the Chime of Harmony from the Temple of Baa once the party has
    // solved Goblinwatch for her. Fixtures: the Goblinwatch code and the chime, found in their dungeons.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({83, 84}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(54); });
    auto chimeTape = tapes.hasItem(static_cast<ItemId>(475));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kJanice)[0]; });
    test.startTaping();

    waitUntilHour(game, 10); // The Town Hall opens at 10 am.
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kJanice, 3);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(543));
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kJanice, 4);
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kJanice, 5); // The Chime of Harmony.
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kJanice, 6); // Without the chime.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(475));
    game.tick();
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kJanice, 6);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{83}, Ids{}, Ids{84}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(chimeTape, tape(false, true, false));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(2000, 5000)); // Goblinwatch, then the chime.
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(2000, 10000));
    EXPECT_EQ(reputationTape, tape(0, 50, 100));
    EXPECT_EQ(topicTape, tape(3u, 4u, 5u, 6u, 7u));
}

GAME_TEST(MM6SideQuestsNewSorpigal, SharryComesHome) {
    // Frank Fairchild at the New Sorpigal Town Hall pays the party for bringing Sharry back from the Shadow Guild
    // Hideout, where the Guild Key opens her cell. Fixtures: the key, found in a chest of the hideout, and a hideout
    // without monsters.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({12, 138}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(48); });
    auto sharryTape = tapes.custom([] { return isMM6SideQuestNpcHired(kSharry); });
    auto keyTape = tapes.hasItem(kGuildKey);
    auto floorTape = tapes.custom([] { return mm6SideQuestIndoorFloorEvent(); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kFrankFairchild)[0]; });
    test.startTaping();

    waitUntilHour(game, 10); // The Town Hall opens at 10 am.
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kFrankFairchild, 324);
    putMM6SideQuestItemInBackpack(kGuildKey);
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd3.odm", 90, "d03.blv");
    walkThroughMM6SideQuestIndoorDoor(game, 4, 22); // Sharry's cell, she asks to go home and joins the party.
    closeMM6SideQuestDialogue(game);
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kFrankFairchild, 325);

    EXPECT_EQ(keyTape, tape(false, true, false)); // The cell door takes the key.
    EXPECT_EQ(floorTape, tape(0, 21, 22, 0)); // The fire trap in front of the cell, then the cell.
    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{138}, Ids{12, 138}, Ids{12}));
    EXPECT_EQ(sharryTape, tape(false, true, false));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(2000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(topicTape, tape(324u, 325u, 0u));
}

GAME_TEST(MM6SideQuestsNewSorpigal, ShadowGuildOrders) {
    // Frank Fairchild at the New Sorpigal Town Hall pays for the orders from the Shadow Guild that prove the Dragoons
    // work for it. Fixture: the orders, found in a dungeon.
    startMM6SideQuestGame(game);
    auto ordersTape = tapes.hasItem(static_cast<ItemId>(504));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kFrankFairchild)[1]; });
    test.startTaping();

    waitUntilHour(game, 10); // The Town Hall opens at 10 am.
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kFrankFairchild, 326); // Without the orders.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(504));
    game.tick();
    askMM6SideQuestNpc(game, "oute3.odm", kTownHall, kFrankFairchild, 326);

    EXPECT_EQ(ordersTape, tape(false, true, false));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(5000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(5000));
    EXPECT_EQ(reputationTape, tape(0, 50));
    EXPECT_EQ(topicTape, tape(326u, 0u));
}

GAME_TEST(MM6SideQuestsNewSorpigal, CobraEggs) {
    // Hejaz Mawsil in New Sorpigal buys cobra eggs, one per question, from the first character who carries one.
    // Fixture: two eggs from the Abandoned Temple, carried by the second and the fourth character.
    startMM6SideQuestGame(game);
    for (int character : {1, 3}) {
        Item egg;
        egg.itemId = kCobraEgg;
        ASSERT_TRUE(pParty->pCharacters[character].inventory.tryAdd(egg));
    }
    auto eggsTape = tapes.totalItemCount(kCobraEgg);
    auto carriersTape = tapes.custom([] {
        return std::pair(static_cast<bool>(pParty->pCharacters[1].inventory.find(kCobraEgg)), static_cast<bool>(pParty->pCharacters[3].inventory.find(kCobraEgg)));
    });
    auto goldTape = tapes.gold();
    test.startTaping();

    for (int question = 0; question < 3; question++)
        askMM6SideQuestNpc(game, "oute3.odm", 67, kHejazMawsil, 312);

    EXPECT_EQ(eggsTape, tape(2, 1, 0));
    EXPECT_EQ(carriersTape, tape(std::pair(true, true), std::pair(false, true), std::pair(false, false)));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(300, 300));
}
