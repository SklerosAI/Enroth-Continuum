#include <algorithm>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6CircusPrizeEvent.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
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
static constexpr int kBlaze = 392;
static constexpr int kCircusDoor = 30;
static constexpr int kCircusDay = 84; // March 28, the first day Blackshire's circus doors open.
static constexpr ItemId kLodestone = static_cast<ItemId>(470);
static constexpr ItemId kHarpyFeather = static_cast<ItemId>(471);
static constexpr ItemId kGoldenPyramid = static_cast<ItemId>(472);
static constexpr ItemId kKegOfWine = static_cast<ItemId>(473);
static constexpr ItemId kFourLeafClover = static_cast<ItemId>(477);
static constexpr ItemId kMagicLamp = static_cast<ItemId>(483);
static constexpr ItemId kGems[] = {static_cast<ItemId>(436), static_cast<ItemId>(439), static_cast<ItemId>(442),
                                   static_cast<ItemId>(443), static_cast<ItemId>(444), static_cast<ItemId>(445)};

struct CircusGame {
    int door;
    int npc;
    int topic;
    Attribute attribute;
};

static constexpr CircusGame kCircusGames[] = {
    {31, 393, 107, ATTRIBUTE_MIGHT},        // Sir William Tarquin.
    {34, 394, 108, ATTRIBUTE_ENDURANCE},    // Pip Darkstone.
    {32, 395, 109, ATTRIBUTE_SPEED},        // Shalaz Zalas.
    {35, 396, 110, ATTRIBUTE_ACCURACY},     // Azure Windsong.
    {36, 397, 111, ATTRIBUTE_LUCK},         // Gnimish Goroth.
    {33, 398, 112, ATTRIBUTE_INTELLIGENCE}, // Teleron Prentice.
};

enum class TradeGoods {
    Armor,
    Weapon,
    Accessory,
    Gem,
};

struct CircusTrade {
    int npc;
    int door;
    int topic;
    ItemId prize;
    TradeGoods goods;
    int thanksText;
};

static constexpr CircusTrade kCircusTrades[] = {
    {324, 57, 129, kGoldenPyramid, TradeGoods::Armor, 446},  // Najat Ramadi.
    {380, 58, 130, kGoldenPyramid, TradeGoods::Weapon, 450}, // Kerman Murian.
    {381, 59, 131, kGoldenPyramid, TradeGoods::Accessory, 451}, // Irbil Baktarian.
    {324, 57, 132, kKegOfWine, TradeGoods::Armor, 446},
    {380, 58, 133, kKegOfWine, TradeGoods::Weapon, 450},
    {381, 59, 134, kKegOfWine, TradeGoods::Accessory, 451},
    {219, 60, 135, kMagicLamp, TradeGoods::Gem, 453}, // Bandar Jahrom.
};

static int carriedCount(ItemId itemId) {
    int result = pParty->pPickedItem.itemId == itemId;
    for (const Character &character : pParty->pCharacters)
        result += std::ranges::distance(character.inventory.entries(itemId));
    return result;
}

static std::string npcText(int id) {
    return pNPCTopics[id - 1].pText;
}

static bool isTradeGoods(ItemId itemId, TradeGoods goods) {
    const ItemType type = pItemTable->items[itemId].type;
    switch (goods) {
    case TradeGoods::Armor: return isArmor(type);
    case TradeGoods::Weapon: return isWeapon(type);
    case TradeGoods::Accessory: return !isArmor(type) && !isWeapon(type);
    case TradeGoods::Gem: return std::ranges::contains(kGems, itemId);
    }
    return false;
}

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

GAME_TEST(MM6SideQuestsBlackshire, CircusGamesAndPrizes) {
    // The circus in Blackshire charges 50 gold a game, and a character at 200 in the game's attribute always wins a
    // lodestone, a harpy feather or a four leaf clover, which lands on the cursor. Blaze the Circus Master turns down
    // fewer than 10 points, and takes every prize for a keg of wine at 10 and for a golden pyramid at 30. Fixtures: the
    // gold for the games, and a first character at 200 in every attribute.
    startMM6SideQuestGame(game);
    restMM6SideQuestPartyUntilDay(game, kCircusDay);
    pParty->SetGold(5000);
    for (const CircusGame &circusGame : kCircusGames)
        pParty->pCharacters[0]._stats[circusGame.attribute] = 200;
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    auto goldTape = tapes.gold();
    auto resultTape = tapes.custom([] { return std::pair(pParty->pPickedItem.itemId, current_npc_text); });
    auto prizesTape = tapes.custom([] {
        return std::tuple(carriedCount(kLodestone), carriedCount(kHarpyFeather), carriedCount(kFourLeafClover));
    });
    auto kegTape = tapes.totalItemCount(kKegOfWine);
    auto pyramidTape = tapes.totalItemCount(kGoldenPyramid);
    test.startTaping();

    askMM6SideQuestNpc(game, "outb2.odm", kCircusDoor, kBlaze, 105);
    for (const CircusGame &circusGame : kCircusGames)
        askMM6SideQuestNpc(game, "outb2.odm", circusGame.door, circusGame.npc, circusGame.topic);
    int games = static_cast<int>(std::size(kCircusGames));
    for (askMM6SideQuestNpc(game, "outb2.odm", kCircusDoor, kBlaze, 105); pParty->pPickedItem.itemId != kKegOfWine && games < 20; games++) {
        askMM6SideQuestNpc(game, "outb2.odm", kCircusGames[0].door, kCircusGames[0].npc, kCircusGames[0].topic);
        askMM6SideQuestNpc(game, "outb2.odm", kCircusDoor, kBlaze, 105);
    }
    for (; mm6::circusPrizeScore(pParty->pCharacters.roster()) < 30 && games < 40; games++)
        askMM6SideQuestNpc(game, "outb2.odm", kCircusGames[0].door, kCircusGames[0].npc, kCircusGames[0].topic);
    askMM6SideQuestNpc(game, "outb2.odm", kCircusDoor, kBlaze, 105);

    EXPECT_EQ(goldTape.adjacentDeltas().unique(), tape(-50));
    EXPECT_EQ(goldTape.delta(), -50 * games);
    EXPECT_EQ(resultTape[1].second, npcText(182)); // Too few points.
    const std::pair<ItemId, int> prizes[] = {{kLodestone, 187}, {kHarpyFeather, 188}, {kFourLeafClover, 189}, {kKegOfWine, 183}, {kGoldenPyramid, 184}};
    for (const auto &[held, text] : resultTape) {
        if (text.empty() || text == npcText(182))
            continue;
        auto prize = std::ranges::find(prizes, held, &std::pair<ItemId, int>::first);
        ASSERT_NE(prize, std::end(prizes)) << std::to_underlying(held);
        EXPECT_EQ(text, npcText(prize->second));
    }
    EXPECT_EQ(prizesTape.front(), std::tuple(0, 0, 0));
    EXPECT_EQ(prizesTape.back(), std::tuple(0, 0, 0));
    EXPECT_EQ(kegTape, tape(0, 1));
    EXPECT_EQ(pyramidTape, tape(0, 1));
    EXPECT_EQ(resultTape.back().first, kGoldenPyramid);
}

GAME_TEST(MM6SideQuestsDragonsand, CircusPrizeTrades) {
    // The circus tents in Dragonsand trade a golden pyramid or a keg of wine for armor with Najat Ramadi, a weapon with
    // Kerman Murian and an accessory with Irbil Baktarian, and Bandar Jahrom trades a magic lamp for a gem. Each takes
    // the prize from whoever carries it and puts the new item on the cursor. Bandar turns down a party without a lamp.
    // Fixtures: three pyramids, three kegs and a lamp, spread over the party.
    startMM6SideQuestGame(game);
    auto tradeTape = tapes.custom([] {
        return std::tuple(carriedCount(kGoldenPyramid), carriedCount(kKegOfWine), carriedCount(kMagicLamp), pParty->pPickedItem.itemId);
    });
    auto textTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outb3.odm", kCircusTrades[6].door, kCircusTrades[6].npc, kCircusTrades[6].topic); // Bandar, without a lamp.
    for (int i = 0; i < std::ssize(kCircusTrades); i++) {
        Item item;
        item.itemId = kCircusTrades[i].prize;
        ASSERT_TRUE(pParty->pCharacters[(i + 1) % 4].inventory.tryAdd(item));
    }
    game.tick();
    for (const CircusTrade &trade : kCircusTrades)
        askMM6SideQuestNpc(game, "outb3.odm", trade.door, trade.npc, trade.topic);

    ASSERT_EQ(tradeTape.size(), 2 + std::ssize(kCircusTrades));
    EXPECT_EQ(tradeTape[0], std::tuple(0, 0, 0, ITEM_NULL));
    EXPECT_EQ(tradeTape[1], std::tuple(3, 3, 1, ITEM_NULL));
    for (int i = 0; i < std::ssize(kCircusTrades); i++) {
        SCOPED_TRACE(kCircusTrades[i].topic);
        const auto &[pyramids, kegs, lamps, held] = tradeTape[i + 2];
        EXPECT_EQ(pyramids + kegs + lamps, std::ssize(kCircusTrades) - 1 - i);
        EXPECT_TRUE(isTradeGoods(held, kCircusTrades[i].goods)) << std::to_underlying(held);
        EXPECT_CONTAINS(textTape, npcText(kCircusTrades[i].thanksText));
    }
    EXPECT_CONTAINS(textTape, npcText(452)); // Bandar's offer.
}
