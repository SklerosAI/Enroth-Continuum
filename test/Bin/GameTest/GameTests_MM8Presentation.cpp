#include <array>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"

#include "Utility/String/Format.h"

static void createProtagonist(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 30 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++attempt) {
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
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
}

static void dismissIntroductoryConversation(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

GAME_TEST(MM8Presentation, TopBarQuickReferenceButton) {
    // MM8's game screen had MM7's buttons, so clicking MM8's quick reference button in the top bar did nothing.
    createProtagonist(game);
    dismissIntroductoryConversation(game);
    auto screenTape = tapes.screen();
    test.startTaping();

    game.moveMouse(mm8HudTopBarButtons[2].position + Pointi(10, 10));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_QUICK_REFERENCE));
}


GAME_TEST(MM8Presentation, MapTypeFollowsFileExtension) {
    // MM8 maps were judged indoor or outdoor by MM7's map ids, so out07 and out08 loaded as indoor maps and ElemE as an
    // outdoor one.
    struct Arrival {
        const char *map;
        Vec3f position; // Where a shipped MoveToMap event puts the party.
        LevelType level;
    };
    const std::array<Arrival, 3> arrivals = {{
        {"out07.odm", Vec3f(-20346, 480, 187), LEVEL_OUTDOOR}, // d43.evt event 501.
        {"out08.odm", Vec3f(57, 14827, 1949), LEVEL_OUTDOOR}, // d26.evt event 501.
        {"eleme.blv", Vec3f(0, 0, 49), LEVEL_INDOOR} // out01.evt event 505.
    }};
    createProtagonist(game);
    dismissIntroductoryConversation(game);
    engine->config->debug.NoActors.setValue(true);
    auto mapTape = tapes.map();
    auto levelTape = tapes.custom([] { return uCurrentlyLoadedLevelType; });
    test.startTaping();

    for (const Arrival &arrival : arrivals)
        game.teleportTo(pMapTable->GetMapInfo(arrival.map), arrival.position, 0);
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("out01.odm"), pMapTable->GetMapInfo("out07.odm"), pMapTable->GetMapInfo("out08.odm"),
                            pMapTable->GetMapInfo("eleme.blv")));
    EXPECT_EQ(levelTape, tape(LEVEL_NULL, LEVEL_OUTDOOR, LEVEL_NULL, LEVEL_OUTDOOR, LEVEL_NULL, LEVEL_INDOOR));
}

GAME_TEST(MM8Presentation, NullDecorationDrawsNothing) {
    // A decoration that MM8's decoration list points at the "null" sprite frame stopped the game when it came into view
    // on Ravenshore.
    createProtagonist(game);
    dismissIntroductoryConversation(game);
    engine->config->debug.NoActors.setValue(true);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    game.teleportTo(ravenshore, Vec3f(2208, 4200, 240), 90); // Facing level decoration 439 at (2208, 4672).
    auto mapTape = tapes.map();
    test.startTaping();
    game.tick();
    EXPECT_EQ(mapTape, tape(ravenshore));
}

GAME_TEST(MM8Presentation, OutdoorMapsShowTheirOwnSkyOnTheFirstVisit) {
    // Every MM8 outdoor map showed plansky3 on the first visit, so Dagger Wound lost its sunset and Shadowspire its storm.
    createProtagonist(game);
    dismissIntroductoryConversation(game);
    engine->config->debug.NoActors.setValue(true);
    auto skyTape = tapes.custom([] {
        return uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && pOutdoor->sky_texture ? pOutdoor->sky_texture->name() : std::string();
    });
    test.startTaping();
    game.tick();
    for (const char *map : {"out06.odm", "out02.odm"}) {
        game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
        game.tick();
    }
    EXPECT_EQ(skyTape, tape<std::string>("sunsetclouds", "", "stormclds", "", "plansky3"));
}
