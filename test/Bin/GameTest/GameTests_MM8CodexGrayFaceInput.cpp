#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8WaterCasterTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "Io/KeyboardActionMapping.h"
#include "Io/Mouse.h"
#include "Library/Logger/LogSink.h"
#include "Library/Logger/Logger.h"
#include "Utility/ScopeGuard.h"

class WarningCounter final : public LogSink {
 public:
    explicit WarningCounter(std::string_view warning) : _warning(warning), _previous(detail::logger->sink()), _level(detail::logger->level()) {
        detail::logger->setLevel(LOG_WARNING);
        detail::logger->setSink(this);
    }

    virtual ~WarningCounter() override {
        detail::logger->setSink(_previous);
        detail::logger->setLevel(_level);
    }

    virtual void write(const LogCategory &category, LogLevel level, std::string_view message) override {
        if (level == LOG_WARNING && message.contains(_warning))
            ++count;
        if (_previous)
            _previous->write(category, level, message);
    }

    int count = 0;

 private:
    std::string_view _warning;
    LogSink *_previous;
    LogLevel _level;
};

GAME_TEST(MM8CodexGrayFaceInput, SpaceWithoutATargetIsQuietAndStillOpensTheChestWhenFacingIt) {
    // Empty interaction must be quiet, and Space must still reach a real object.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f approach(-19212, 4872, 564);
    game.teleportTo(map, approach, 0, -15);
    WarningCounter warning("Invalid ID reached!");
    auto warnings = tapes.custom([&] { return warning.count; });
    auto chest = tapes.custom(chestWindow);
    auto gold = tapes.gold();
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    ASSERT_FALSE(engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid);
    pressSpace(game);
    ASSERT_EQ(chest, tape(-1));
    EXPECT_EQ(warnings, tape(0));
    EXPECT_EQ(screens, tape(SCREEN_GAME));
    game.teleportTo(map, approach, 180, -15);
    pressSpace(game);

    EXPECT_EQ(chest, tape(-1, 0));
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_CHEST));
    EXPECT_EQ(gold.size(), 1);
    EXPECT_EQ(warnings, tape(0));
}

GAME_TEST(MM8CodexGrayFaceInput, TurningInThePlaneOfAirDoesNotLogEveryRejectedLight) {
    // The Plane of Air generated repeated warnings when its visible stationary lights filled the stack.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const MapId air = pMapTable->GetMapInfo("elema.odm");
    game.teleportTo(air, Vec3f(1657, 182, 776), 0);
    game.goToGame();
    Vec3f overlook(22000, 22000, 0);
    overlook.z = pOutdoor->pTerrain.heightByPos(overlook) + 1;
    game.teleportTo(air, overlook, 225);

    WarningCounter warning("Too many stationary lights!");
    auto &fix = engine->config->gameplay.FixStationaryLightSpam;
    ASSERT_TRUE(fix.value());
    MM_AT_SCOPE_EXIT(fix.setValue(true));
    auto &turnSpeed = engine->config->settings.TurnSpeed;
    const int previousTurnSpeed = turnSpeed.value();
    MM_AT_SCOPE_EXIT(turnSpeed.setValue(previousTurnSpeed));
    turnSpeed.setValue(8);
    auto warnings = tapes.custom([&] { return warning.count; });
    auto lights = tapes.custom([] { return pStationaryLightsStack->GetNumLights(); });
    auto yaw = tapes.custom([] { return pParty->_viewYaw; });
    auto map = tapes.map();
    auto screen = tapes.screen();
    test.startTaping();
    game.tick();
    game.pressKey(PlatformKey::KEY_LEFT);
    game.tick();
    game.releaseKey(PlatformKey::KEY_LEFT);

    EXPECT_EQ(warnings, tape(0));
    ASSERT_EQ(lights, tape(400u));
    EXPECT_EQ(yaw.size(), 2);
    EXPECT_EQ(map, tape(air));
    EXPECT_EQ(screen, tape(SCREEN_GAME));
    fix.setValue(false);
    game.tick();
    EXPECT_GT(warnings.back(), 0);
    EXPECT_EQ(lights, tape(400u));
}

static WindowType currentMenuWindow() {
    return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL;
}

static void holdSpellbookConfirmation(EngineController &game, SpellId spell, WindowType destination) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_SPELLBOOK));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    const int native = mm8::nativeSpellNumber(spell).value() - 1;
    game.pressGuiButton(fmt::format("SpellBook_School{}", native / 11));
    game.tick();
    const std::string buttonId = fmt::format("SpellBook_Spell{}", native % 11);
    game.pressGuiButton(buttonId);
    game.tick();
    const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, buttonId, &GUIButton::id);
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    game.pressButton(BUTTON_LEFT, (*button)->rect.center());
    for (int frame = 0; frame < 3 && currentMenuWindow() != destination; ++frame)
        game.tick();
    ASSERT_EQ(currentMenuWindow(), destination);
}

GAME_TEST(MM8CodexGrayFaceInput, TownPortalWaitsForAFreshClickWithMouseLookEnabled) {
    // Town Portal could inherit the spell confirmation click in mouse look.
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_TOWN_PORTAL));
    const MapId start = engine->_currentLoadedMapId;
    pParty->_questBits.set(static_cast<QuestBit>(185));
    const Pointi daggerWoundMarker(470, 313);
    auto windows = tapes.custom(currentMenuWindow);
    auto look = tapes.custom([] { return mouse->_mouseLook; });
    auto map = tapes.map();
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    auto mana = charTapes.mp(0);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F10);
    game.tick();
    ASSERT_EQ(look.back(), Io::Mouse::Enabled);
    ASSERT_NO_FATAL_FAILURE(holdSpellbookConfirmation(game, SPELL_WATER_TOWN_PORTAL, WINDOW_TOWN_PORTAL));
    ASSERT_EQ(windows.back(), WINDOW_TOWN_PORTAL);
    ASSERT_EQ(look.back(), Io::Mouse::Suspended);
    EXPECT_EQ(mana, tape(100));
    EXPECT_EQ(position.size(), 1);

    game.moveMouse(daggerWoundMarker);
    game.releaseButton(BUTTON_LEFT, daggerWoundMarker);
    game.tick();
    ASSERT_EQ(windows.back(), WINDOW_TOWN_PORTAL);
    EXPECT_EQ(look.back(), Io::Mouse::Suspended);
    EXPECT_EQ(mana, tape(100));
    ASSERT_EQ(position.size(), 1);
    game.pressAndReleaseButton(BUTTON_LEFT, daggerWoundMarker);
    game.tick();

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(look.back(), Io::Mouse::Enabled);
    EXPECT_EQ(map, tape(start));
    EXPECT_EQ(position, tape(position.front(), Vec2f(7924, 5335)));
    EXPECT_EQ(mana, tape(100, 80));
}

GAME_TEST(MM8CodexGrayFaceInput, LloydsBeaconWaitsForAFreshClickWithMouseLookEnabled) {
    // Lloyd's Beacon could inherit the spell confirmation click in mouse look.
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
    const Pointi fifthSlot(376, 364);
    auto windows = tapes.custom(currentMenuWindow);
    auto look = tapes.custom([] { return mouse->_mouseLook; });
    auto map = tapes.map();
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    auto beacons = charTapes.custom(0, [](const Character &character) {
        return std::array{character.vBeacons[0].has_value(), character.vBeacons[1].has_value(), character.vBeacons[2].has_value(),
                          character.vBeacons[3].has_value(), character.vBeacons[4].has_value()};
    });
    auto mana = charTapes.mp(0);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F10);
    game.tick();
    ASSERT_EQ(look.back(), Io::Mouse::Enabled);
    ASSERT_NO_FATAL_FAILURE(holdSpellbookConfirmation(game, SPELL_WATER_LLOYDS_BEACON, WINDOW_LLOYDS_BEACON));
    ASSERT_EQ(windows.back(), WINDOW_LLOYDS_BEACON);
    ASSERT_EQ(look.back(), Io::Mouse::Suspended);
    EXPECT_EQ(beacons, tape(std::array{false, false, false, false, false}));
    EXPECT_EQ(mana, tape(100));

    game.moveMouse(fifthSlot);
    game.releaseButton(BUTTON_LEFT, fifthSlot);
    game.tick();
    ASSERT_EQ(windows.back(), WINDOW_LLOYDS_BEACON);
    EXPECT_EQ(look.back(), Io::Mouse::Suspended);
    EXPECT_EQ(beacons, tape(std::array{false, false, false, false, false}));
    EXPECT_EQ(mana, tape(100));
    game.pressAndReleaseButton(BUTTON_LEFT, fifthSlot);
    game.tick();
    game.tick(); // The book closes after the beacon is set.

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_LLOYDS_BEACON, WINDOW_NULL));
    EXPECT_EQ(look.back(), Io::Mouse::Enabled);
    EXPECT_EQ(map.size(), 1);
    EXPECT_EQ(position.size(), 1);
    EXPECT_EQ(beacons, tape(std::array{false, false, false, false, false}, std::array{false, false, false, false, true}));
    EXPECT_EQ(mana, tape(100, 70));
}
