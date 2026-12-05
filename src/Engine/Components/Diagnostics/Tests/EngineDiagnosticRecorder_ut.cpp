#include "Testing/Unit/UnitTest.h"

#include "Engine/Components/Diagnostics/EngineDiagnosticRecorder.h"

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
