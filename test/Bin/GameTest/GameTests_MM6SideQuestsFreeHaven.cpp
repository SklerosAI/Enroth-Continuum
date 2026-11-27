#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"

#include "MM6SideQuests.h"

using Ids = std::vector<int>;

static constexpr int kGabrielCartman = 171;
static constexpr int kZoltanPhelps = 76;
static constexpr int kCarloTormini = 200;
static constexpr int kSherell = 155;
static constexpr ItemId kCellKey = static_cast<ItemId>(566);
static constexpr int kWinstonSchezar = 290;
static constexpr int kLordOfFire = 298;

struct CollectibleBuyer {
    int npc;
    int door;
    int topic;
    ItemId item;
    int thanksText;
};

static constexpr CollectibleBuyer kCollectibleBuyers[] = {
    {329, 100, 113, static_cast<ItemId>(462), 191}, // Lawrence Aleman, temple gongs.
    {369, 113, 114, static_cast<ItemId>(465), 193}, // Lon Miller, bones.
    {370, 114, 115, static_cast<ItemId>(470), 195}, // Davis Carp, lodestones.
    {179, 103, 116, static_cast<ItemId>(471), 197}, // Bonnie Rotterdam, harpy feathers.
    {368, 112, 117, static_cast<ItemId>(472), 393}, // Renee Blackburn, golden pyramids.
    {371, 115, 118, static_cast<ItemId>(473), 395}, // Nick Fenster, kegs of wine.
    {372, 116, 119, static_cast<ItemId>(476), 397}, // Sy Roth, teeth.
    {374, 118, 120, static_cast<ItemId>(477), 404}, // Geoff Southy, four leaf clovers.
    {375, 119, 121, static_cast<ItemId>(482), 406}, // Dillan Robinson, amber.
};

GAME_TEST(MM6SideQuestsFreeHaven, EthricsSkull) {
    // Gabriel Cartman in Free Haven pays for Ethric's skull and leaves town. Fixture: the skull, found in Ethric's tomb.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({129}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(41); });
    auto skullTape = tapes.hasItem(static_cast<ItemId>(464));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto gabrielTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kGabrielCartman].house), mm6SideQuestTopics(kGabrielCartman)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc2.odm", 68, kGabrielCartman, 305);
    askMM6SideQuestNpc(game, "outc2.odm", 68, kGabrielCartman, 306); // Without the skull.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(464));
    game.tick();
    askMM6SideQuestNpc(game, "outc2.odm", 68, kGabrielCartman, 306);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{129}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(skullTape, tape(false, true, false));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(7500));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(15000));
    EXPECT_EQ(gabrielTape, tape(std::pair(295, 305u), std::pair(295, 306u), std::pair(0, 0u)));
}

GAME_TEST(MM6SideQuestsFreeHaven, ZoltansArtifact) {
    // Zoltan Phelps in Free Haven pays for finding Mordred and lets the party keep it. Fixture: Mordred, found in the
    // Dragoons' Keep.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({137}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(47); });
    auto mordredTape = tapes.hasItem(static_cast<ItemId>(400));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto zoltanTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kZoltanPhelps].house), mm6SideQuestTopics(kZoltanPhelps)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc2.odm", 69, kZoltanPhelps, 322);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(400));
    game.tick();
    askMM6SideQuestNpc(game, "outc2.odm", 69, kZoltanPhelps, 323);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{137}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(mordredTape, tape(false, true));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(30000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(reputationTape, tape(0, 100));
    EXPECT_EQ(zoltanTape, tape(std::pair(296, 322u), std::pair(296, 323u), std::pair(0, 0u)));
}

GAME_TEST(MM6SideQuestsFreeHaven, SherellComesHome) {
    // Carlo Tormini in Free Haven pays for bringing Sherell back from the cannibals' temple, where the Cell Key opens her
    // cell. Fixtures: the key, found in a chest of the temple, and a temple without monsters.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({6, 140}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(50); });
    auto sherellTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kSherell].house), isMM6SideQuestNpcHired(kSherell)); });
    auto keyTape = tapes.hasItem(kCellKey);
    auto floorTape = tapes.custom([] { return mm6SideQuestIndoorFloorEvent(); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kCarloTormini)[0]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc2.odm", 70, kCarloTormini, 331);
    putMM6SideQuestItemInBackpack(kCellKey);
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd2.odm", 93, "t3.blv");
    walkThroughMM6SideQuestIndoorDoor(game, 19, 30); // Sherell's cell, she joins the party.
    closeMM6SideQuestDialogue(game);
    askMM6SideQuestNpc(game, "outc2.odm", 70, kCarloTormini, 332);

    EXPECT_EQ(keyTape, tape(false, true, false)); // The cell door takes the key.
    EXPECT_EQ(floorTape, tape(0, 30, 0));
    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{140}, Ids{6, 140}, Ids{6}));
    EXPECT_EQ(sherellTape.front().second, false);
    EXPECT_EQ(sherellTape.back(), std::pair(297, false));
    EXPECT_CONTAINS(sherellTape, std::pair(sherellTape.front().first, true));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(1500));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(topicTape, tape(331u, 332u, 0u));
}

GAME_TEST(MM6SideQuestsFreeHaven, CollectibleBuyers) {
    // Nine collectors in Free Haven each buy one kind of item from whoever in the party carries it, note the offer in
    // the autonotes, and Lon Miller's bones cost reputation. Lawrence Aleman turns down a party without a gong. Fixture:
    // one of each item, the gong with the fourth character, the rest spread over the party.
    startMM6SideQuestGame(game);
    auto itemsTape = tapes.custom([] {
        std::vector<int> result;
        for (const CollectibleBuyer &buyer : kCollectibleBuyers)
            for (const Character &character : pParty->pCharacters)
                result.insert(result.end(), std::ranges::distance(character.inventory.entries(buyer.item)), std::to_underlying(buyer.item));
        return result;
    });
    auto goldTape = tapes.gold();
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto autonoteTape = tapes.custom([] {
        std::vector<int> result;
        for (int note = 98; note <= 106; note++)
            if (pParty->_autonoteBits[note])
                result.push_back(note);
        return result;
    });
    auto textTape = tapes.custom([] { return current_npc_text; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc2.odm", kCollectibleBuyers[0].door, kCollectibleBuyers[0].npc, kCollectibleBuyers[0].topic);
    for (int i = 0; i < std::ssize(kCollectibleBuyers); i++) {
        Item item;
        item.itemId = kCollectibleBuyers[i].item;
        ASSERT_TRUE(pParty->pCharacters[(i + 3) % 4].inventory.tryAdd(item));
    }
    game.tick();
    for (const CollectibleBuyer &buyer : kCollectibleBuyers)
        askMM6SideQuestNpc(game, "outc2.odm", buyer.door, buyer.npc, buyer.topic);

    EXPECT_EQ(itemsTape, tape(Ids{}, Ids{462, 465, 470, 471, 472, 473, 476, 477, 482}, Ids{465, 470, 471, 472, 473, 476, 477, 482},
                              Ids{470, 471, 472, 473, 476, 477, 482}, Ids{471, 472, 473, 476, 477, 482}, Ids{472, 473, 476, 477, 482},
                              Ids{473, 476, 477, 482}, Ids{476, 477, 482}, Ids{477, 482}, Ids{482}, Ids{}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(2000, 1000, 5, 10, 1000, 300, 500, 25, 500));
    EXPECT_EQ(reputationTape, tape(0, -50));
    EXPECT_EQ(autonoteTape, tape(Ids{}, Ids{98}, Ids{98, 99}, Ids{98, 99, 100}, Ids{98, 99, 100, 101}, Ids{98, 99, 100, 101, 102},
                                 Ids{98, 99, 100, 101, 102, 103}, Ids{98, 99, 100, 101, 102, 103, 104},
                                 Ids{98, 99, 100, 101, 102, 103, 104, 105}, Ids{98, 99, 100, 101, 102, 103, 104, 105, 106}));
    EXPECT_CONTAINS(textTape, std::string(pNPCTopics[190 - 1].pText)); // Lawrence Aleman's offer.
    for (const CollectibleBuyer &buyer : kCollectibleBuyers)
        EXPECT_CONTAINS(textTape, std::string(pNPCTopics[buyer.thanksText - 1].pText));
}

GAME_TEST(MM6SideQuestsBootlegBay, CrystalOfTheFist) {
    // Winston Schezar in Bootleg Bay pays for destroying the crystal in the Temple of the Fist and leaves town.
    // Fixtures: the temple has no monsters, and the party teleports from its door to the crystal.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({21, 134}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(45); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto winstonTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kWinstonSchezar].house), mm6SideQuestTopics(kWinstonSchezar)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outd2.odm", 52, kWinstonSchezar, 315);
    askMM6SideQuestNpc(game, "outd2.odm", 52, kWinstonSchezar, 316); // The crystal still stands.
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd2.odm", 91, "t2.blv");
    useMM6SideQuestIndoorEvent(game, 9); // The crystal.
    askMM6SideQuestNpc(game, "outd2.odm", 52, kWinstonSchezar, 316);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{134}, Ids{21, 134}, Ids{21}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(3000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(reputationTape, tape(0, 50));
    EXPECT_EQ(winstonTape, tape(std::pair(416, 315u), std::pair(416, 316u), std::pair(0, 0u)));
}

GAME_TEST(MM6SideQuestsBootlegBay, LordOfFire) {
    // The Lord of Fire in his hall below Bootleg Bay asks the party to unward two doors, which take a piece of amber
    // each, and thanks it with experience. Fixtures: the hall has no monsters, the party teleports inside it, and the
    // two pieces of amber, found in the caverns.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({41, 71, 145}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(57); });
    auto amberTape = tapes.totalItemCount(static_cast<ItemId>(482));
    auto experienceTape = charTapes.experience(3);
    auto topicsTape = tapes.custom([] { return mm6SideQuestTopics(kLordOfFire); });
    test.startTaping();

    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd2.odm", 90, "d04.blv");
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(482));
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(482));
    useMM6SideQuestIndoorEvent(game, 52); // The Lord of Fire speaks.
    selectMM6SideQuestDialogueTopic(game, 357);
    closeMM6SideQuestDialogue(game);
    useMM6SideQuestIndoorEvent(game, 10); // The first warded door.
    useMM6SideQuestIndoorEvent(game, 20); // The second one.
    useMM6SideQuestIndoorEvent(game, 52);
    selectMM6SideQuestDialogueTopic(game, 360);
    closeMM6SideQuestDialogue(game);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{41}, Ids{41, 145}, Ids{41, 71, 145}, Ids{41, 71}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(amberTape, tape(0, 2, 1, 0));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(topicsTape, tape(std::vector<unsigned>{357, 358, 359}, std::vector<unsigned>{360, 358, 359}, std::vector<unsigned>{360, 358, 0}));
}
