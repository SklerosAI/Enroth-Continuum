#include <algorithm>

#include "Testing/Game/GameTest.h"

#include "Arcomage/Arcomage.h"

#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIWindow.h"

static void createArcomageHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Arcomage, NativeVenuesPayOnceAndRequireAllElevenWins) {
    createArcomageHero(game);
    pParty->SetGold(0);
    int expectedGold = 0;
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house) {
        const HouseId tavern = static_cast<HouseId>(house);
        ASSERT_EQ(houseTable[tavern].uType, HOUSE_TYPE_TAVERN);
        recordArcomageGameResult(tavern, false);
        EXPECT_FALSE(pParty->mm8ArcomageWins[house - mm8::kFirstArcomageTavern]);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageChampionQuest)]);
        recordArcomageGameResult(tavern, true);
        expectedGold += static_cast<int>(houseTable[tavern].fPriceMultiplier * 100);
        EXPECT_EQ(pParty->GetGold(), expectedGold);
        EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageChampionQuest)], house == mm8::kLastArcomageTavern);
        EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(house - 43)]);
        recordArcomageGameResult(tavern, true);
        EXPECT_EQ(pParty->GetGold(), expectedGold);
    }
    EXPECT_EQ(pParty->uNumArcomageWins, 22);
    EXPECT_EQ(pParty->uNumArcomageLoses, 11);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(36)]);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(37)]);
    EXPECT_TRUE(std::ranges::all_of(pParty->pArcomageWins, [](bool won) { return !won; }));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_FALSE(pParty->warlordRingClaimed);
}

GAME_TEST(MM8Arcomage, NativeTonkHandInAndRewardChestGate) {
    createArcomageHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    ASSERT_TRUE(mm8::isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), 18, engine->_localEventMap));
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(173)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house)
        recordArcomageGameResult(static_cast<HouseId>(house), true);
    const int64_t initialExperience = pParty->pCharacters[0].experience;
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_EQ(pParty->pCharacters[0].experience, initialExperience + 50000);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    EXPECT_EQ(pNPCStats->pNPCData[410].dialogue_2_evt_id, 0);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHEST);
}
