#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIWindow.h"
#include "Utility/ScopeGuard.h"

GAME_TEST(MM8Hazards, LavaBurnsOnlyAPartyStandingInIt) {
    // Lava burned a party that was in the air above it.
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("d38.blv"), Vec3f(2304, -9664, 1), 0); // The middle of a lava pool.
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer <= pParty->GetPlayingTime(); ++frame)
        game.tick(); // The lava burns the party for the first time.
    ASSERT_GE(pParty->floor_face_id, 0);
    ASSERT_TRUE(pIndoor->faces[pParty->floor_face_id].attributes & FACE_IsLava);
    ASSERT_GT(pParty->_6FC_water_lava_timer, pParty->GetPlayingTime());
    const float ground = pParty->pos.z;
    for (bool jump : {false, true}) {
        SCOPED_TRACE(jump);
        for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer - pParty->GetPlayingTime() > 52_ticks; ++frame)
            game.tick(); // Stand in the lava until the next burn is a few frames away.
        const Time burnDue = pParty->_6FC_water_lava_timer;
        auto frames = tapes.custom([&] {
            return std::tuple(pParty->pos.z > ground + 1, pParty->GetPlayingTime() > pParty->_6FC_water_lava_timer, pParty->pCharacters[0].health);
        });
        test.startTaping();
        if (jump)
            game.pressAndReleaseKey(PlatformKey::KEY_X);
        for (int frame = 0; frame < 30 && pParty->_6FC_water_lava_timer == burnDue; ++frame)
            game.tick();
        test.stopTaping();
        ASSERT_NE(pParty->_6FC_water_lava_timer, burnDue);
        const auto airborne = frames.map([](const auto &frame) { return std::get<0>(frame); }).unique();
        EXPECT_EQ(airborne, jump ? tape(true, false) : tape(false)); // The jump key press runs the take-off frame.
        const int health = std::get<2>(frames.front());
        EXPECT_EQ(frames.contains(std::tuple(true, true, health)), jump); // The burn came due while the party was in the air.
        EXPECT_FALSE(frames.contains([&](const auto &frame) { return std::get<0>(frame) && std::get<2>(frame) != health; }));
        EXPECT_FALSE(std::get<0>(frames.back()));
        EXPECT_LT(std::get<2>(frames.back()), health);
    }
}
