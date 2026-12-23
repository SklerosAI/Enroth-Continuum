#include <array>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

static void startNewGameThroughInput(EngineController &game) {
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}


GAME_TEST(MM6Rest, ExhaustionClosesTheRestScreenOnce) {
    // A party dying of exhaustion in the rest screen queued repeated exit overlays and crashed after the window closed.
    auto deathsTape = tapes.deaths();
    auto screenTape = tapes.screen();
    auto goldTape = tapes.gold();
    auto hpTape = charTapes.hps();
    startNewGameThroughInput(game);
    pParty->SetFood(0);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    for (int day = 0; day < 40 && pParty->uNumDeaths == 0; day++) {
        if (current_screen_type != SCREEN_REST)
            break;
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        for (int frame = 0; remainingRestTime > 0_ticks && current_screen_type == SCREEN_REST && frame < 1000; frame++)
            game.tick();
    }
    for (int frame = 0; pParty->uNumDeaths == 0 && frame < 100; frame++)
        game.tick();

    EXPECT_EQ(deathsTape, tape(0, 1));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(goldTape, tape(200, 0));
    EXPECT_EQ(hpTape.back(), std::vector<int>({1, 1, 1, 1}));
}

GAME_TEST(MM6Rest, WaitAndEscapeInOneFrame) {
    // A fast wait click followed by Escape freed the rest button before its pressed overlay drew its label.
    auto screenTape = tapes.screen();
    auto deathsTape = tapes.deaths();
    startNewGameThroughInput(game);
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_Wait1Hour");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(deathsTape, tape(0));
}

GAME_TEST(MM6DroppedItems, ReleasedItemsFollowTheMouse) {
    // Released MM6 items always flew straight ahead rather than toward the mouse pointer.
    for (bool left : {true, false}) {
        test.prepareForNextTest();
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto throwsTape = tapes.custom([] {
            std::vector<Vec3f> result;
            for (const SpriteObject &sprite : pSpriteObjects)
                if ((sprite.uAttributes & SPRITE_DROPPED_BY_PLAYER) && sprite.containing_item.itemId == static_cast<ItemId>(160))
                    result.push_back(sprite.vVelocity);
            return result;
        });
        startNewGameThroughInput(game);
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0);
        Item herb;
        herb.itemId = static_cast<ItemId>(160);
        pParty->pCharacters[0].inventory.clear();
        ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(herb));
        test.startTaping();

        game.goToInventory(0);
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33));
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(left ? 80 : 400, 100));
        game.tick();

        EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(160), ITEM_NULL));
        ASSERT_EQ(throwsTape.back().size(), 1u);
        EXPECT_GT(throwsTape.back()[0].x, 0);
        EXPECT_GT(throwsTape.back()[0].z, 0);
        if (left) {
            EXPECT_GT(throwsTape.back()[0].y, 1);
        } else {
            EXPECT_LT(throwsTape.back()[0].y, -1);
        }
    }
}

GAME_TEST(MM7Rest, WaitAndEscapeInOneFrame) {
    // A fast wait click followed by Escape left a pressed overlay pointing at the closed rest window and crashed MM7.
    auto screenTape = tapes.screen();
    auto deathsTape = tapes.deaths();
    game.startNewGame();
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_Wait1Hour");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(deathsTape, tape(0));
}

GAME_TEST(MM7Rest, FarHostileMonsterDoesNotStopRest) {
    // A hostile monster more than about 46000 units from the party overflowed the distance check and counted as near,
    // so the party couldn't rest anywhere on the map.
    auto screenTape = tapes.screen();
    game.startNewGame();
    game.spawnMonster(pParty->pos + Vec3f(-33000, -33000, 0), static_cast<MonsterId>(1), SPAWN_DUMMY); // Near the map's corner.
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_REST));
}

GAME_TEST(MM7Rest, NearHostileMonsterStopsRest) {
    // A hostile monster next to the party keeps it from resting.
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    game.startNewGame();
    game.spawnMonster(pParty->pos + Vec3f(1000, 0, 0), static_cast<MonsterId>(1), SPAWN_DUMMY);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR));
}
