#include <algorithm>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != classType; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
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

static void enterHouse(EngineController &game, Vec3f doorstep, int yaw) {
    // Teleports in front of a Dagger Wound Island door and presses Space.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), doorstep, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

GAME_TEST(MM8Houses, Boat) {
    // Entering the Dagger Wound Island boat read MM7's route table and crashed.
    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(17000, 21554, 192), 0); // The Windling's dock.
    game.pressGuiButton("HouseDialogue_Option0"); // Four days to Ravenshore.
    game.tick(25); // The captain's line plays before the boat sails.
    game.skipLoadingScreen();
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("out01.odm"), pMapTable->GetMapInfo("out02.odm")));
    EXPECT_EQ(goldTape, tape(200, 125)); // 50 gold times the Windling's 1.5.
    EXPECT_EQ(dayTape, tape(0, 4));
    EXPECT_EQ(pParty->pos, Vec3f(8609, -15609, 265));
    EXPECT_EQ(pParty->_viewYaw, 0);
}
