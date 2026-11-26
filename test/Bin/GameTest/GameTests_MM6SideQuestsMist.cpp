#include <cstdint>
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

static constexpr int kCharlesDSorpigal = 37;
static constexpr int kBertrandScrivner = 46;
static constexpr int kKathleenMester = 165;
static constexpr int kEleanorVanderbilt = 267;
static constexpr int kJohnSilver = 294;
static constexpr int kLorettaFleise = 14;
static constexpr int kAnthonyStone = 16;
static constexpr int kCleric = 3;
static constexpr int kDruid = 15;

static void waitUntilHour(EngineController &game, int hour) {
    // The party stands still while game time passes, a frame is 3 game seconds.
    for (int frame = 0; frame < 28800 && pParty->GetPlayingTime().toCivilTime().hour != hour; ++frame)
        game.tick();
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().hour, hour);
}

GAME_TEST(MM6SideQuestsMist, SilverHelmEnemiesList) {
    // Charles D'Sorpigal at the Mist Town Hall pays for the Silver Helms' enemies list from their outpost, and the
    // mayor Bertrand Scrivner changes his mind about them. Fixture: the list, found in the outpost.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({125}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(38); });
    auto listTape = tapes.hasItem(static_cast<ItemId>(503));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto topicsTape = tapes.custom([] { return std::pair(mm6SideQuestTopics(kCharlesDSorpigal)[0], mm6SideQuestTopics(kBertrandScrivner)[0]); });
    test.startTaping();

    waitUntilHour(game, 10); // The Town Hall opens at 10 am.
    askMM6SideQuestNpc(game, "oute2.odm", 13, kCharlesDSorpigal, 292);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(503));
    game.tick();
    askMM6SideQuestNpc(game, "oute2.odm", 13, kCharlesDSorpigal, 293);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{125}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(listTape, tape(false, true, false));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(3000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(15000));
    EXPECT_EQ(reputationTape, tape(0, 50));
    EXPECT_EQ(topicsTape, tape(std::pair(292u, 294u), std::pair(293u, 294u), std::pair(0u, 295u)));
}

GAME_TEST(MM6SideQuestsMist, KathleenMesterOpensThePassage) {
    // A passage on the Mist map takes the party along only once it has visited Kathleen Mester, who tells of the
    // raiders from the islands.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({301}); });
    auto positionTape = tapes.custom([] { return pParty->pos; });
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kKathleenMester)[0]; });
    test.startTaping();

    useMM6SideQuestOutdoorEvent(game, "oute2.odm", 91); // Before the visit.
    askMM6SideQuestNpc(game, "oute2.odm", 61, kKathleenMester, 398);
    useMM6SideQuestOutdoorEvent(game, "oute2.odm", 91);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{301}));
    EXPECT_EQ(positionTape.back(), Vec3f(-18176, -1072, 96));
    EXPECT_EQ(topicTape, tape(398u, 0u));
}

GAME_TEST(MM6SideQuestsSilverCove, MonolithAltar) {
    // Eleanor Vanderbilt in Silver Cove pays for defacing the altar of the Celestial Order in the Monolith, which also
    // gives clerics and druids personality, and leaves town. Fixtures: the Monolith has no monsters, and the party
    // teleports from its door to the altar.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({23, 131}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(43); });
    auto personalityTape = tapes.custom([] {
        std::vector<int> result;
        for (const Character &character : pParty->pCharacters)
            result.push_back(character._stats[ATTRIBUTE_PERSONALITY]);
        return result;
    });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto eleanorTape = tapes.custom([] { return std::pair(std::to_underlying(pNPCStats->pNPCData[kEleanorVanderbilt].house), mm6SideQuestTopics(kEleanorVanderbilt)[0]); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outd1.odm", 69, kEleanorVanderbilt, 310);
    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd1.odm", 151, "d13.blv");
    useMM6SideQuestIndoorEvent(game, 24); // The altar.
    askMM6SideQuestNpc(game, "outd1.odm", 69, kEleanorVanderbilt, 311);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{131}, Ids{23, 131}, Ids{23}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    ASSERT_EQ(personalityTape.size(), 2);
    for (int i = 0; i < 4; i++) {
        const int clazz = std::to_underlying(pParty->pCharacters[i].classType);
        EXPECT_EQ(personalityTape.back()[i] - personalityTape.front()[i], clazz == kCleric || clazz == kDruid ? 5 : 0) << "Character " << i;
    }
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(3000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(15000));
    EXPECT_EQ(reputationTape, tape(0, 50));
    EXPECT_EQ(eleanorTape, tape(std::pair(385, 310u), std::pair(385, 311u), std::pair(0, 0u)));
}

GAME_TEST(MM6SideQuestsSilverCove, AnkhOfSirJohnSilver) {
    // The ghost of Sir John Silver in the Silver Helm stronghold tells of Gerrard's ankh. Loretta Fleise takes the
    // ankh as proof that the Temple of Baa bought the Silver Helms, and Anthony Stone pays for the news. Fixtures: the
    // stronghold has no monsters, the party teleports from its door to the ghost, and the ankh, which Gerrard carries.
    startMM6SideQuestGame(game);
    auto ankhTape = tapes.hasItem(static_cast<ItemId>(448));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto topicsTape = tapes.custom([] { return std::pair(mm6SideQuestTopics(kLorettaFleise)[2], mm6SideQuestTopics(kAnthonyStone)[2]); });
    test.startTaping();

    engine->config->debug.NoActors.setValue(true);
    enterMM6SideQuestDungeon(game, "outd1.odm", 150, "d12.blv");
    useMM6SideQuestIndoorEvent(game, 23); // Sir John Silver's ghost.
    selectMM6SideQuestDialogueTopic(game, 300);
    closeMM6SideQuestDialogue(game);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(448));
    askMM6SideQuestNpc(game, "outd1.odm", 34, kLorettaFleise, 362);
    askMM6SideQuestNpc(game, "outc1.odm", 33, kAnthonyStone, 364);

    EXPECT_EQ(ankhTape, tape(false, true, false));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(5000));
    EXPECT_EQ(topicsTape, tape(std::pair(0u, 0u), std::pair(362u, 363u), std::pair(0u, 364u), std::pair(0u, 0u)));
}
