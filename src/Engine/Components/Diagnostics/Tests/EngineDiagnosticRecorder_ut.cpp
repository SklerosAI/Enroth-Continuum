#include <array>
#include <memory>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Components/Diagnostics/EngineDiagnosticRecorder.h"
#include "Engine/Party.h"

UNIT_TEST(EngineDiagnostics, MouseRetainsRelativeMovementAndButtons) {
    PlatformMouseEvent event;
    event.type = EVENT_MOUSE_MOVE;
    event.pos = {150, 200};
    event.rel = {-7, 12};
    event.button = BUTTON_LEFT;
    event.buttons = BUTTON_LEFT | BUTTON_RIGHT;
    event.isDoubleClick = true;
    const Json data = diagnosticInput(event);
    EXPECT_EQ(data["x"], 150);
    EXPECT_EQ(data["y"], 200);
    EXPECT_EQ(data["dx"], -7);
    EXPECT_EQ(data["dy"], 12);
    EXPECT_EQ(data["buttons"], static_cast<int>(event.buttons));
    EXPECT_EQ(data["double"], true);
}

UNIT_TEST(EngineDiagnostics, ControllerAxisAndKeysAreNotDropped) {
    PlatformGamepadAxisEvent axis;
    axis.type = EVENT_GAMEPAD_AXIS;
    axis.axis = PlatformKey::KEY_GAMEPAD_LEFTSTICK_LEFT;
    axis.value = -0.375f;
    const Json data = diagnosticInput(axis);
    EXPECT_EQ(data["axis"], static_cast<int>(axis.axis));
    EXPECT_FLOAT_EQ(data["value"].get<float>(), -0.375f);

    PlatformGamepadKeyEvent key;
    key.type = EVENT_GAMEPAD_KEY_RELEASE;
    key.key = PlatformKey::KEY_GAMEPAD_A;
    EXPECT_EQ(diagnosticInput(key)["key"], static_cast<int>(key.key));
    EXPECT_EQ(diagnosticInput(key)["type"], static_cast<int>(EVENT_GAMEPAD_KEY_RELEASE));
}

UNIT_TEST(EngineDiagnostics, TextAndWindowEventsAreDurableWithoutNativePointers) {
    PlatformTextInputEvent text;
    text.type = EVENT_TEXT_INPUT;
    text.text = "Atlas \"quoted\"\nname";
    EXPECT_EQ(diagnosticInput(text)["text"], text.text);
    PlatformResizeEvent resize;
    resize.type = EVENT_WINDOW_RESIZE;
    resize.size = {1280, 960};
    EXPECT_EQ(diagnosticInput(resize)["width"], 1280);
    EXPECT_EQ(diagnosticInput(resize)["height"], 960);
    PlatformWindowEvent close;
    close.type = EVENT_WINDOW_CLOSE_REQUEST;
    EXPECT_EQ(diagnosticInput(close)["type"], static_cast<int>(EVENT_WINDOW_CLOSE_REQUEST));
    PlatformNativeEvent native;
    native.type = EVENT_NATIVE;
    native.nativeEvent = &resize;
    EXPECT_TRUE(diagnosticInput(native).is_null());
}

UNIT_TEST(EngineDiagnostics, ModifierAndRepeatInformationIsPreserved) {
    PlatformKeyEvent key;
    key.type = EVENT_KEY_PRESS;
    key.key = PlatformKey::KEY_R;
    key.mods = MOD_CTRL | MOD_SHIFT;
    key.isAutoRepeat = true;
    const Json data = diagnosticInput(key);
    EXPECT_EQ(data["key"], static_cast<int>(key.key));
    EXPECT_EQ(data["mods"], static_cast<std::uint32_t>(key.mods));
    EXPECT_EQ(data["repeat"], true);
}

UNIT_TEST(EngineDiagnostics, MainMenuDefaultPartyProjectsWithoutAnActiveCharacter) {
    EXPECT_TRUE(diagnosticPartyState(nullptr).is_null());
    auto party = std::make_unique<Party>();
    ASSERT_FALSE(party->hasActiveCharacter());
    const Json state = diagnosticPartyState(party.get());
    EXPECT_TRUE(state["party"]["active_character"].is_null());
    ASSERT_EQ(state["characters"].size(), party->pCharacters.size());
    for (size_t slot = 0; slot < party->pCharacters.size(); ++slot) {
        EXPECT_EQ(state["characters"][slot]["hp"], party->pCharacters[slot].health);
        EXPECT_EQ(state["characters"][slot]["mp"], party->pCharacters[slot].mana);
    }
    EXPECT_FALSE(party->hasActiveCharacter());  // Observation must not select a default body.
}

UNIT_TEST(EngineDiagnostics, ActivePartyProjectionUsesActualOccupiedOwnersAcrossTitles) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        SCOPED_TRACE(static_cast<int>(title));
        auto party = std::make_unique<Party>();
        party->pCharacters.configureForTitle(title);
        if (title == GameTitle::MM8) {
            party->pCharacters.setActiveRosterIds(std::array<size_t, 3>{49, 2, 7});
            party->pCharacters.rosterAt(40).health = 999;  // A retained but unoccupied body must not enter the projection.
        }
        for (size_t slot = 0; slot < party->pCharacters.size(); ++slot) {
            party->pCharacters[slot].health = 20 + slot;
            party->pCharacters[slot].mana = 40 + slot;
        }
        party->pos = {10, -20, 30};
        party->playing_time = Time::fromTicks(1234);
        const int active = static_cast<int>(party->pCharacters.size()) - 1;
        party->setActiveCharacterIndex(active);
        const Json state = diagnosticPartyState(party.get());
        EXPECT_EQ(state["party"]["active_character"], active);
        EXPECT_EQ(state["party"]["x"], 10);
        EXPECT_EQ(state["party"]["y"], -20);
        EXPECT_EQ(state["party"]["playing_ticks"], 1234);
        ASSERT_EQ(state["characters"].size(), party->pCharacters.size());
        for (size_t slot = 0; slot < party->pCharacters.size(); ++slot) {
            EXPECT_EQ(state["characters"][slot]["hp"], 20 + slot);
            EXPECT_EQ(state["characters"][slot]["mp"], 40 + slot);
        }
        EXPECT_EQ(party->activeCharacterIndex(), active);
        party->setActiveCharacterIndex(-1);
        const Json inactive = diagnosticPartyState(party.get());
        EXPECT_TRUE(inactive["party"]["active_character"].is_null());
        EXPECT_EQ(inactive["characters"], state["characters"]);
        EXPECT_FALSE(party->hasActiveCharacter());
    }
}

UNIT_TEST(EngineDiagnostics, EmptyInactiveOccupiedViewDoesNotInventSlotZero) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->pCharacters.setActiveRosterIds({});
    ASSERT_FALSE(party->hasActiveCharacter());
    ASSERT_TRUE(party->pCharacters.empty());
    const Json state = diagnosticPartyState(party.get());
    EXPECT_TRUE(state["party"]["active_character"].is_null());
    EXPECT_TRUE(state["characters"].empty());
    EXPECT_FALSE(party->hasActiveCharacter());
    EXPECT_TRUE(party->pCharacters.empty());
}
