#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Utility/ScopeGuard.h"

GAME_TEST(MM8BookSideInteractions, ScriptlessWallClickShowsFeedbackBesideScriptedExit) {
    // A click on the scriptless entrance wall leaves an earlier status line in place.
    auto &fix = engine->config->gameplay.FixMM8ScriptlessFaceFeedback;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        engine->config->debug.NoActors.setValue(true);
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));

        const MapId dungeon = pMapTable->GetMapInfo("d18.blv");
        game.teleportTo(dungeon, {-500, -1567, -63}, 90); // The arrival from out05 event 503.
        game.goToGame();

        constexpr int wall = 0;
        constexpr int exitDoor = 57;
        constexpr int exitEvent = 501;
        ASSERT_TRUE(pIndoor->faces[wall].Clickable());
        ASSERT_EQ(pIndoor->faces[wall].eventId, 454);
        ASSERT_FALSE(engine->_localEventMap.hasEvent(454));
        ASSERT_TRUE(pIndoor->faces[exitDoor].Clickable());
        ASSERT_EQ(pIndoor->faces[exitDoor].eventId, exitEvent);

        auto position = tapes.custom([] { return pParty->pos.xy(); });
        auto status = tapes.statusBar();
        auto exitOffered = tapes.custom([&] { return offersDungeonDialog(exitEvent); });
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, {-416, -1380}, 35));
        EXPECT_GT((position.back() - position.front()).length(), 100);
        ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, pIndoor->faces[wall].boundingBox.center().xy()));
        game.pressGuiButton("Game_Minimap");
        game.tick();
        game.pointMouseAtFace(wall);
        ASSERT_EQ(status.back(), pMapTable->pInfos[dungeon].name);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(status.back(), fixed ? localization->str(LSTR_NOTHING_HERE) : pMapTable->pInfos[dungeon].name);
        EXPECT_EQ(exitOffered, tape(false));

        ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, pIndoor->faces[exitDoor].boundingBox.center().xy()));
        game.pointMouseAtFace(exitDoor);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(exitOffered, tape(false, true));
        test.stopTaping();
    }
}
