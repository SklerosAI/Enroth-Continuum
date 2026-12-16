#include <cmath>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8GFPresentationTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Timer.h"
#include "Utility/ScopeGuard.h"

namespace perception_path_test {

static void scene(EngineController &game) {
    // Spatial/skill fixture only. Native geometry, falling and hint events remain live.
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game, CLASS_MM8_DARK_ELF));
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    game.teleportTo(temple, {2304, 2304, -351}, 0, 25); // Controller angles are degrees, not engine yaw units.
    journey_test::closeToGame(game);
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    ASSERT_EQ(pIndoor->GetSector(pParty->pos + Vec3f(0, 0, pParty->eyeLevel)), 8);
    ASSERT_EQ(pMapTable->pInfos[temple].perceptionDifficulty, 0);
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    ASSERT_TRUE(pIndoor->faces[1811].attributes & FACE_IsSecret); // Original ceiling marks the falling-room path.
    ASSERT_FALSE(pIndoor->faces[438].attributes & FACE_IsSecret); // Floor hint is initially withheld by the native script.
    ASSERT_FALSE(pIndoor->faces[438].Ethereal());
    ASSERT_TRUE(pIndoor->faces[521].Ethereal());
    ASSERT_EQ(engine->_persistentVariables.mapVars[11], 0);
}

static void revealFloorHintByFalling(EngineController &game) {
    const MapId temple = engine->_currentLoadedMapId;
    for (int fall = 0; fall < 3; ++fall) {
        // Each placement is a declared spatial fixture. Normal ticks land on the safe plate to rearm event452,
        // then fall through the unchanged illusory floor to the original bottom plate/event451.
        game.teleportTo(temple, {2304, 2304, -351}, 0, 0);
        for (int frame = 0; frame < 32 && engine->_persistentVariables.mapVars[12]; ++frame)
            game.tick();
        ASSERT_EQ(engine->_persistentVariables.mapVars[12], 0);
        ASSERT_GT(pParty->pos.z, -400);
        game.teleportTo(temple, {2304, 2800, -351}, 0, 0);
        for (int frame = 0; frame < 256 && engine->_persistentVariables.mapVars[11] != fall + 1; ++frame)
            game.tick();
        ASSERT_EQ(engine->_persistentVariables.mapVars[11], fall + 1);
        ASSERT_LT(pParty->pos.z, -900);
        EXPECT_EQ(bool(pIndoor->faces[438].attributes & FACE_IsSecret), fall == 2);
    }
    ASSERT_TRUE(pIndoor->faces[438].attributes & FACE_IsSecret);
    ASSERT_FALSE(pIndoor->faces[438].Ethereal());
    ASSERT_TRUE(pIndoor->faces[521].Ethereal());
}

static float pulse() {
    const auto timer = animTimer->time().realtimeMilliseconds() >> 4;
    return (std::sin(static_cast<float>(timer) / 30) + 1) / 2;
}

static void waitPulse(EngineController &game, bool red) {
    for (int frame = 0; frame < 512 && (red ? pulse() > 0.05f : pulse() < 0.95f); ++frame)
        game.tick();
    ASSERT_TRUE(red ? pulse() <= 0.05f : pulse() >= 0.95f);
}

static int redPixels(const RgbaImage &image) {
    int count = 0;
    for (int y = 40; y < 340; ++y)
        for (int x = 8; x < 632; ++x) {
            const Color pixel = image[y][x];
            if (pixel.r > 20 && pixel.r > pixel.g * 3 / 2 + 10 && pixel.r > pixel.b * 3 / 2 + 10)
                ++count;
        }
    return count;
}

} // namespace perception_path_test

GAME_TEST(MM8Perception, NativeFallingRoomKeepsHighPerceptionAndThirdFallFloorHint) {
    const bool actors = engine->config->debug.NoActors.value();
    const bool damage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(actors); engine->config->debug.NoDamage.setValue(damage));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true); // Isolated hint/geometry fixture, not natural campaign survival.
    ASSERT_NO_FATAL_FAILURE(perception_path_test::scene(game));
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue::none());
    game.tick();
    EXPECT_TRUE(pParty->checkPartyPerceptionAgainstCurrentMap()); // Native D05 difficulty is zero.
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(20, MASTERY_NOVICE));
    game.tick();
    ASSERT_GE(hero.GetPerception(), 20);
    EXPECT_TRUE(pParty->checkPartyPerceptionAgainstCurrentMap());
    EXPECT_TRUE(engine->is_saturate_faces);
    ASSERT_NO_FATAL_FAILURE(perception_path_test::revealFloorHintByFalling(game));
}

GAME_TEST(MM8Perception, DISABLED_NativeFallingFloorCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_PERCEPTION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const bool actors = engine->config->debug.NoActors.value();
    const bool damage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(actors); engine->config->debug.NoDamage.setValue(damage));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(perception_path_test::scene(game));
    const auto capture = [&](const char *name) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        EXPECT_TRUE(isOffscreenCapturePath(path.c_str()));
        const auto image = drawOffscreenGameFrame(game, true);
        writeOffscreenCapture(path.c_str(), image);
        return perception_path_test::redPixels(image);
    };
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue::none());
    game.tick();
    ASSERT_NO_FATAL_FAILURE(perception_path_test::waitPulse(game, true));
    capture("native-low-ceiling-red");
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(20, MASTERY_NOVICE));
    game.tick();
    ASSERT_GE(hero.GetPerception(), 20);
    ASSERT_NO_FATAL_FAILURE(perception_path_test::waitPulse(game, true));
    const int redCeiling = capture("high-ceiling-red");
    ASSERT_NO_FATAL_FAILURE(perception_path_test::waitPulse(game, false));
    const int brightCeiling = capture("high-ceiling-bright");
    EXPECT_GT(redCeiling, brightCeiling + 100);
    ASSERT_NO_FATAL_FAILURE(perception_path_test::revealFloorHintByFalling(game));
    game.teleportTo(engine->_currentLoadedMapId, {2304, 2304, -351}, 0, -25);
    ASSERT_NO_FATAL_FAILURE(perception_path_test::waitPulse(game, true));
    const int redFloor = capture("high-floor-red");
    ASSERT_NO_FATAL_FAILURE(perception_path_test::waitPulse(game, false));
    const int brightFloor = capture("high-floor-bright");
    EXPECT_TRUE(engine->is_saturate_faces);
    EXPECT_GT(redFloor, brightFloor + 100);
}
