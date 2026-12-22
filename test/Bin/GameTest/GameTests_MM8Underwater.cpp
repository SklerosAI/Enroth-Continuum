#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Io/KeyboardActionMapping.h"

struct Site {
    std::string_view map;
    Vec3f arrival;
};

constexpr std::array<Site, 2> kSites = {{
    {"out06.odm", Vec3f(4400, 20736, 1)}, // Flat Shadowspire ground with no model or decoration nearby.
    {"elemw.odm", Vec3f(-6144, -20528, 1)}, // Where out08.evt event 508, the portal from Ravage Roaming, puts the party.
}};

static void arrive(EngineController &game, const Site &site) {
    game.teleportTo(pMapTable->GetMapInfo(site.map), site.arrival, 0);
    landOnArrivalFloor(game);
}

static int heightAboveFloor() {
    return static_cast<int>(pParty->pos.z - arrivalFloor().z);
}

GAME_TEST(MM8Underwater, PlaneOfWaterLetsThePartySwimUpAndDownWithoutFly) {
    // The fly up key did nothing in the Plane of Water without Fly. There it lifts the party, the party stays up once
    // the key is let go, and the fly down key takes it back to the floor. On dry ground the key does nothing.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    enum class Phase { ARRIVING, RISING, HOVERING, SINKING };
    using enum Phase;
    int siteIndex = -1;
    Phase phase = ARRIVING;
    auto frames = tapes.custom([&] {
        return std::tuple(siteIndex, phase, pParty->FlyActive(), static_cast<bool>(pParty->bFlying), heightAboveFloor());
    });
    auto health = charTapes.hp(0);
    const PlatformKey up = keyboardActionMapping->keyFor(INPUT_ACTION_FLY_UP);
    const PlatformKey down = keyboardActionMapping->keyFor(INPUT_ACTION_FLY_DOWN);
    test.startTaping();
    game.tick();

    for (int index = 0; index < std::ssize(kSites); ++index) {
        siteIndex = index;
        phase = ARRIVING;
        arrive(game, kSites[index]);
        phase = RISING;
        game.pressKey(up);
        game.tick(5);
        game.releaseKey(up);
        phase = HOVERING;
        game.tick(10); // The party stays where the key left it.
        phase = SINKING;
        game.pressKey(down);
        for (int frame = 0; frame < 30 && heightAboveFloor() > 1; ++frame)
            game.tick(); // The party swims back down.
        game.releaseKey(down);
        game.tick();
    }

    const auto atSite = [&](int index) {
        return frames.filter([index](const auto &frame) { return std::get<0>(frame) == index; });
    };
    const auto inPhase = [](const auto &frames, Phase phase) {
        return frames.filter([phase](const auto &frame) { return std::get<1>(frame) == phase; });
    };
    const auto flying = [](const auto &frame) { return std::get<3>(frame); };
    const auto height = [](const auto &frame) { return std::get<4>(frame); };
    const auto dry = atSite(0);
    EXPECT_EQ(dry.map(flying).unique(), tape(false));
    for (Phase phase : {RISING, HOVERING, SINKING})
        EXPECT_LE(inPhase(dry, phase).map(height).max(), 1);
    const auto water = atSite(1);
    EXPECT_EQ(water.map([](const auto &frame) { return std::get<2>(frame); }).unique(), tape(false));
    EXPECT_EQ(water.map(flying).unique(), tape(false, true, false));
    const auto hover = inPhase(water, HOVERING);
    EXPECT_GT(hover.map(height).min(), 100);
    EXPECT_LE(height(water.back()), 1);
    EXPECT_EQ(health.size(), 1);
}

GAME_TEST(MM8Underwater, JumpInThePlaneOfWaterRisesFarHigherThanOnDryGround) {
    // The Plane of Water pulled a jumping party down as hard as dry ground does. Underwater the pull is a fifth of that,
    // so the same jump rises more than twice as high before the party sinks back to the floor.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    int siteIndex = -1;
    auto frames = tapes.custom([&] { return std::pair(siteIndex, heightAboveFloor()); });
    test.startTaping();
    game.tick();

    for (int index = 0; index < std::ssize(kSites); ++index) {
        siteIndex = -1;
        arrive(game, kSites[index]);
        siteIndex = index;
        game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_JUMP));
        game.tick();
        for (int frame = 0; frame < 100 && heightAboveFloor() > 1; ++frame)
            game.tick(); // The party rises and comes back down.
    }

    std::array<int, 2> apex = {};
    for (int index = 0; index < std::ssize(kSites); ++index) {
        SCOPED_TRACE(kSites[index].map);
        const auto jump = frames.filter([index](const auto &frame) { return frame.first == index; }).map([](const auto &frame) { return frame.second; });
        apex[index] = jump.max();
        EXPECT_GT(apex[index], 32);
        EXPECT_LE(jump.back(), 1);
    }
    EXPECT_GT(apex[1], 2 * apex[0]);
}

GAME_TEST(MM8Underwater, PartyRecalledHighOverThePlaneOfWaterSinksToTheFloorUnhurt) {
    // A party high above the Plane of Water's floor fell onto it and was hurt like on dry ground. Underwater it sinks to
    // the floor unhurt, while the same drop onto Shadowspire's ground hurts it.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    int siteIndex = -1;
    auto frames = tapes.custom([&] { return std::pair(siteIndex, pParty->pCharacters[0].health); });
    test.startTaping();
    game.tick();

    for (int index = 0; index < std::ssize(kSites); ++index) {
        siteIndex = -1;
        arrive(game, kSites[index]);
        siteIndex = index;
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos + Vec3f(0, 0, 800), 0); // A Lloyd's Beacon recall to a spot marked this high.
        for (int frame = 0; frame < 100 && heightAboveFloor() > 1; ++frame)
            game.tick(); // The party drops to the floor.
        game.tick(); // Fall damage lands on the frame after the party touches the floor.
    }

    const auto health = [&](int index) {
        return frames.filter([index](const auto &frame) { return frame.first == index; }).map([](const auto &frame) { return frame.second; });
    };
    EXPECT_EQ(health(0).size(), 2);
    EXPECT_LT(health(0).delta(), 0);
    EXPECT_EQ(health(1).size(), 1);
}

GAME_TEST(MM8Underwater, PlaneOfWaterLetsThePartyCastFromTheSpellbookAndWithTheQuickSpellKey) {
    // The party casts in the Plane of Water from the spellbook and with the quick spell key. MM8 never refuses a spell
    // underwater the way MM7 does in the Shoals.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_PROTECTION_FROM_WATER);
    hero.setSpellKnown(SPELL_WATER_ICE_BOLT);
    hero.mana = 100;
    arrive(game, kSites[1]);
    auto resistance = charTapes.resistance(0, ATTRIBUTE_RESIST_WATER);
    auto mana = charTapes.mp(0);
    auto bolt = tapes.custom([] {
        return std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_WATER_ICE_BOLT;
        });
    });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.castSpell(0, SPELL_WATER_PROTECTION_FROM_WATER);
    game.tick(); // A spellbook cast lands on the frame after the confirm click.
    for (int frame = 0; frame < 100 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick(); // The caster recovers from the spell.
    game.castQuickSpell(0, SPELL_WATER_ICE_BOLT);

    EXPECT_EQ(resistance.size(), 2);
    EXPECT_GT(resistance.back(), resistance.front());
    EXPECT_EQ(mana.size(), 3);
    EXPECT_FALSE(mana.adjacentDeltas().contains([](int delta) { return delta >= 0; }));
    EXPECT_TRUE(bolt.contains(true));
    EXPECT_FALSE(status.contains("You can not do that while you are underwater!"));
}

GAME_TEST(MM8Underwater, DISABLED_CapturePlaneOfWater) {
    // Frames for review: the Plane of Water's floor at its arrival point and the view after swimming up, and dry
    // Shadowspire ground for contrast.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    arrive(game, kSites[1]);
    capture("water-floor");
    const PlatformKey up = keyboardActionMapping->keyFor(INPUT_ACTION_FLY_UP);
    game.pressKey(up);
    game.tick(10); // The party swims up for a second.
    game.releaseKey(up);
    game.tick();
    ASSERT_GT(heightAboveFloor(), 100);
    capture("water-risen");
    arrive(game, kSites[0]);
    capture("shadowspire");
}
