#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8OpeningTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"

GAME_TEST(MM8Journey, EastPortalApproachStopsInsideTheWaypoint) {
    // A held run skipped the narrow approach to the portal between steering samples.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(journey_test::createJourneyHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const Vec2f approach = journey_test::eastPortalApproach;
    const Vec3f start(approach.x - 112, approach.y, 737);
    game.teleportTo(island, start, 0);
    auto map = tapes.map();
    auto x = tapes.custom([] { return pParty->pos.x; });
    auto y = tapes.custom([] { return pParty->pos.y; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, approach, 70));
    test.stopTaping();
    EXPECT_EQ(map, tape(island));
    EXPECT_EQ(y, tape(approach.y));
    ASSERT_EQ(x.size(), 2);
    EXPECT_EQ(x.front(), start.x);
    EXPECT_GE(x.back(), approach.x - 70);
    EXPECT_LT(x.back(), approach.x);
}

GAME_TEST(MM8JourneyProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    journey_test::createJourneyHero(game);
    ASSERT_EQ(pParty->uNumDeaths, 0);
    journey_test::phase("created");
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    // Cross plate 451 first, while the opening raid's first pirates still stand.
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true, journey_test::startToPortal451));
    ASSERT_NO_FATAL_FAILURE(journey_test::attackAuthoredHostile(game, test, tapes, charTapes));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkRoute(game, journey_test::portal452ToStart));
    ASSERT_NO_FATAL_FAILURE(journey_test::sellStartingSpare(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::recruit(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::castClericSpell(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true, journey_test::clericToPortal451));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkRoute(game, journey_test::portal452ToStart));
    ASSERT_NO_FATAL_FAILURE(opening_actions_test::lootNearbyOpeningChest(game));
    game.tick(8); // Flush completed input before opening the ordinary Save menu.
    ASSERT_EQ(pParty->uNumDeaths, 0);
    saveClassProfile(game, true);
    const auto primary = journey_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    ASSERT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    journey_test::phase("ordinary-save-written");
}

GAME_TEST(MM8JourneyProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    journey_test::phase("fresh-load");
    const Vec3f before = pParty->pos;
    journey_test::tap(game, PlatformKey::KEY_UP, 4);
    EXPECT_GT((pParty->pos - before).xy().length(), 1);
    // A fresh process continues actual movement on the retained roster and timeline.
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true, journey_test::startToPortal451));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    game.tick(8);
    ASSERT_EQ(pParty->uNumDeaths, primary->party().uNumDeaths);
    journey_test::tap(game, PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = journey_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    journey_test::phase("continued-and-quicksaved");
}

GAME_TEST(MM8JourneyProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = journey_test::saved("save000.mm8");
    const auto quick = journey_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectDurableParty(quick->party(), primary->party()));
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    const int yaw = pParty->_viewYaw;
    journey_test::tap(game, PlatformKey::KEY_LEFT, 3);
    EXPECT_NE(pParty->_viewYaw, yaw);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    journey_test::phase("retained-primary-and-quick-verified");
}

GAME_TEST(MM8JourneyProfile, DISABLED_CaptureRecruitedInventory) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_JOURNEY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string path = std::string(stem) + "-recruited-inventory.png";
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(journey_test::recruit(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    game.goToInventory(0);
    game.moveMouse({620, 460});
    game.tick();
    const auto frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(path.c_str(), frame);
}

GAME_TEST(MM8JourneyProfile, DISABLED_CaptureOpeningChest) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_OPENING_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(opening_actions_test::lootNearbyOpeningChest(game, [&] {
        const std::string path = std::string(stem) + "-opening-chest.png";
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        const auto frame = drawOffscreenGameFrame(game, true);
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        writeOffscreenCapture(path.c_str(), frame);
    }));
}
