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

#include "MM6CampaignChain.h"
#include "MM6SideQuests.h"

using Ids = std::vector<int>;

static constexpr int kJoanneCravitz = 118;
static constexpr int kEmmanuel = 108;
static constexpr int kMariaTrepan = 212;
static constexpr int kBalthasar = 295;
static constexpr int kHumphrey = 4;
static constexpr int kTwillen = 87;
static constexpr int kYoungTwillen = 41;
static constexpr int kEmilLime = 201;
static constexpr ItemId kPearlOfPurity = static_cast<ItemId>(459);
static constexpr ItemId kPearlOfPutrescence = static_cast<ItemId>(458);

GAME_TEST(MM6SideQuestsBlackshire, EmmanuelComesHome) {
    // Joanne Cravitz in Blackshire pays for bringing her husband Emmanuel back from the Temple of the Snake, and he
    // moves back home. Fixtures: the temple has no monsters, and the party teleports from its door to his cage.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({136, 203}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(46); });
    auto emmanuelTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kEmmanuel].house), isMM6SideQuestNpcHired(kEmmanuel)); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kJoanneCravitz)[0]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outb2.odm", 57, kJoanneCravitz, 317);
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outb2.odm", 90, "t8.blv");
    useMM6SideQuestIndoorEvent(game, 25); // Emmanuel's cage, he joins the party.
    closeMM6SideQuestDialogue(game);
    askMM6SideQuestNpc(game, "outb2.odm", 57, kJoanneCravitz, 318);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{136}, Ids{136, 203}, Ids{203}));
    EXPECT_EQ(emmanuelTape.front().second, false);
    EXPECT_CONTAINS(emmanuelTape, std::pair(emmanuelTape.front().first, true));
    EXPECT_EQ(emmanuelTape.back(), std::pair(254, false));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(500));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(20000));
    EXPECT_EQ(topicTape, tape(317u, 318u, 0u));
}

GAME_TEST(MM6SideQuestsBlackshire, WerewolfAltarAndThePearls) {
    // Maria Trepan in Blackshire pays for destroying the werewolves' altar in the Lair of the Wolf. The ghost of
    // Balthasar there tells of the Pearl of Purity, the party digs it up and breaks the altar with it, Wilbur
    // Humphrey keeps the pearl, and the ghost takes the werewolf leader's Pearl of Putrescence. Fixtures: the lair has
    // no monsters, the party teleports inside it, and the Pearl of Putrescence, which the werewolf leader carries.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({17, 20, 35, 141, 142, 143}); });
    auto mariaAwardTape = tapes.custom([] { return mm6SideQuestAwardHolders(52); });
    auto ghostAwardTape = tapes.custom([] { return mm6SideQuestAwardHolders(51); });
    auto purityTape = tapes.hasItem(kPearlOfPurity);
    auto putrescenceTape = tapes.hasItem(kPearlOfPutrescence);
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto humphreyTape = tapes.custom([] { return mm6SideQuestTopics(kHumphrey)[2]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outb2.odm", 54, kMariaTrepan, 334);
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outb2.odm", 91, "d17.blv");
    useMM6SideQuestIndoorEvent(game, 90); // The ghost of Balthasar.
    selectMM6SideQuestDialogueTopic(game, 339); // The Pearl of Purity.
    selectMM6SideQuestDialogueTopic(game, 340); // The Pearl of Putrescence.
    closeMM6SideQuestDialogue(game);
    useMM6SideQuestIndoorEvent(game, 56); // Where the pearl is buried. It comes in hand.
    game.pressGuiButton("Game_Character1");
    game.tick();
    useMM6SideQuestIndoorEvent(game, 54); // The altar.
    putMM6SideQuestItemInBackpack(kPearlOfPutrescence);
    useMM6SideQuestIndoorEvent(game, 90);
    selectMM6SideQuestDialogueTopic(game, 341);
    closeMM6SideQuestDialogue(game);
    askMM6SideQuestNpc(game, "outb2.odm", 54, kMariaTrepan, 335);
    askMM6SideQuestNpc(game, "outd3.odm", 43, kHumphrey, 342);

    EXPECT_EQ(bitsTape.front(), Ids{});
    EXPECT_CONTAINS(bitsTape, Ids({20, 141, 142, 143}));
    EXPECT_CONTAINS(bitsTape, Ids({17, 20, 141, 142, 143}));
    EXPECT_EQ(bitsTape.back(), Ids({17, 20, 35}));
    EXPECT_EQ(purityTape, tape(false, true, false));
    EXPECT_EQ(putrescenceTape, tape(false, true, false));
    EXPECT_EQ(mariaAwardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(ghostAwardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(4000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(5000, 20000, 10000)); // The ghost, Maria, then Humphrey.
    EXPECT_EQ(reputationTape, tape(0, 100));
    EXPECT_EQ(humphreyTape, tape(0u, 342u, 0u));
}

GAME_TEST(MM6SideQuestsBlackshire, TwillensStatuettes) {
    // Twillen in Blackshire leaves the party a chest with five statuettes. Once each stands on its pedestal in Sweet
    // Water, Kriegspire, Dragonsand, the Mire of the Damned and Bootleg Bay, a young Twillen moves into his house and
    // thanks the party.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({219, 220, 221, 222, 223, 224, 225, 226}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(56); });
    auto statuettesTape = tapes.custom([] {
        int count = 0;
        for (int item = 450; item <= 454; item++)
            count += pParty->hasItem(static_cast<ItemId>(item));
        return count;
    });
    auto twillenTape = tapes.custom([] {
        return std::pair(std::to_underlying(pNPCStats->pNPCData[kTwillen].house), std::to_underlying(pNPCStats->pNPCData[kYoungTwillen].house));
    });
    auto experienceTape = charTapes.experience(3);
    test.startTaping();

    askMM6SideQuestNpc(game, "outb2.odm", 56, kTwillen, 351);
    for (int item = 450; item <= 454; item++) {
        useMM6SideQuestOutdoorEvent(game, "outb2.odm", 73); // The chest Twillen left.
        takeMM6CampaignChainChestItem(game, 7, static_cast<ItemId>(item));
    }
    useMM6SideQuestOutdoorEvent(game, "outa1.odm", 103); // Tiger.
    useMM6SideQuestOutdoorEvent(game, "outb1.odm", 150); // Bear.
    useMM6SideQuestOutdoorEvent(game, "outb3.odm", 105); // Eagle.
    useMM6SideQuestOutdoorEvent(game, "outc3.odm", 221); // Wolf.
    useMM6SideQuestOutdoorEvent(game, "outd2.odm", 221); // Dragon.
    askMM6SideQuestNpc(game, "outb2.odm", 56, kYoungTwillen, 354);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{219, 220}, Ids{219, 220, 222}, Ids{219, 220, 222, 223}, Ids{219, 220, 222, 223, 224},
                             Ids{219, 220, 222, 223, 224, 225}, Ids{219, 220, 222, 223, 224, 225, 226}, Ids{220, 221, 222, 223, 224, 225, 226}));
    EXPECT_EQ(statuettesTape.front(), 0);
    EXPECT_CONTAINS(statuettesTape, 5);
    EXPECT_EQ(statuettesTape.back(), 0);
    EXPECT_EQ(twillenTape, tape(std::pair(253, 0), std::pair(0, 253), std::pair(0, 0)));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(75000));
}

GAME_TEST(MM6SideQuestsKriegspire, JeweledEgg) {
    // Emil Lime in Kriegspire pays for his jeweled egg from Castle Kriegspire and leaves town. Fixture: the egg, found
    // in the castle.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({144}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(55); });
    auto eggTape = tapes.hasItem(static_cast<ItemId>(480));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto emilTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kEmilLime].house), mm6SideQuestTopics(kEmilLime)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outb1.odm", 56, kEmilLime, 355);
    askMM6SideQuestNpc(game, "outb1.odm", 56, kEmilLime, 356); // Without the egg.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(480));
    game.tick();
    askMM6SideQuestNpc(game, "outb1.odm", 56, kEmilLime, 356);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{144}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(eggTape, tape(false, true, false));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(5000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(50000));
    EXPECT_EQ(reputationTape, tape(0, 100));
    EXPECT_EQ(emilTape, tape(std::pair(245, 355u), std::pair(245, 356u), std::pair(0, 0u)));
}
