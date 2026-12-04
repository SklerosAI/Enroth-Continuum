#include <memory>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Core/Trace/EventTrace.h"
#include "Core/Trace/PaintEvent.h"

#include "Library/Json/Json.h"
#include "Library/Platform/Interface/PlatformWindow.h"
#include "Library/Platform/Null/NullPlatform.h"

UNIT_TEST(EventTrace, TextInputLiteralKeepsExactTextAndPaintSequence) {
    // Literal protocol input is independent of the writer. Text stays UTF-8 here; consumer admission is separate.
    const std::string literal = R"json({
        "header": {"saveFileSize": 1234, "config": [], "afterLoadRandomState": 73},
        "trace": [
            {"type": "paint", "tickCount": 700, "randomState": 11},
            {"type": "keyPress", "key": "A", "mods": "shift", "isAutoRepeat": false},
            {"type": "textInput", "text": "A \"quoted\" \\ \u00e9 \u03a9 \ud83d\ude00\r\n\t"},
            {"type": "textInput", "text": ""},
            {"type": "keyRelease", "key": "A", "mods": "shift", "isAutoRepeat": false},
            {"type": "paint", "tickCount": 716, "randomState": 29}
        ]
    })json";
    const std::string expected = "A \"quoted\" \\ \xC3\xA9 \xCE\xA9 \xF0\x9F\x98\x80\r\n\t";
    NullPlatform platform(NullPlatformOptions{});
    auto window = platform.createWindow();
    EventTrace decoded = EventTrace::fromJsonBlob(Blob::fromString(literal), window.get());
    ASSERT_EQ(decoded.events.size(), 6u);
    EXPECT_EQ(decoded.header.saveFileSize, 1234);
    EXPECT_EQ(decoded.header.afterLoadRandomState, 73);
    EXPECT_EQ(decoded.events[0]->type, EVENT_PAINT);
    EXPECT_EQ(decoded.events[1]->type, EVENT_KEY_PRESS);
    EXPECT_EQ(decoded.events[2]->type, EVENT_TEXT_INPUT);
    EXPECT_EQ(decoded.events[3]->type, EVENT_TEXT_INPUT);
    EXPECT_EQ(decoded.events[4]->type, EVENT_KEY_RELEASE);
    EXPECT_EQ(decoded.events[5]->type, EVENT_PAINT);
    const auto *text = dynamic_cast<const PlatformTextInputEvent *>(decoded.events[2].get());
    ASSERT_NE(text, nullptr);
    EXPECT_EQ(text->text, expected);
    EXPECT_EQ(text->window, window.get());
    const auto *empty = dynamic_cast<const PlatformTextInputEvent *>(decoded.events[3].get());
    ASSERT_NE(empty, nullptr);
    EXPECT_TRUE(empty->text.empty());
    EXPECT_EQ(empty->window, window.get());
    const auto *key = dynamic_cast<const PlatformKeyEvent *>(decoded.events[1].get());
    ASSERT_NE(key, nullptr);
    EXPECT_EQ(key->window, window.get());
    EXPECT_EQ(key->key, PlatformKey::KEY_A);
    EXPECT_EQ(key->mods, PlatformModifiers(MOD_SHIFT));
    EXPECT_FALSE(key->isAutoRepeat);
    const auto *first = dynamic_cast<const PaintEvent *>(decoded.events.front().get());
    const auto *last = dynamic_cast<const PaintEvent *>(decoded.events.back().get());
    ASSERT_NE(first, nullptr);
    ASSERT_NE(last, nullptr);
    EXPECT_EQ(first->tickCount, 700);
    EXPECT_EQ(last->tickCount, 716);
    EXPECT_EQ(first->randomState, 11);
    EXPECT_EQ(last->randomState, 29);
    const Blob encoded = EventTrace::toJsonBlob(decoded);
    const Json json = Json::parse(encoded.str());
    EXPECT_EQ(json.at("trace"), Json::parse(literal).at("trace"));
    EXPECT_FALSE(json.at("trace").at(2).contains("window")); // Pointers never become protocol payload.
    EXPECT_FALSE(json.at("trace").at(3).contains("window"));
}

UNIT_TEST(EventTrace, TextInputCloneOwnsPayloadAndReplayRebindsItsWindow) {
    NullPlatform platform(NullPlatformOptions{});
    auto recordedWindow = platform.createWindow();
    auto replayWindow = platform.createWindow();
    PlatformTextInputEvent original;
    original.type = EVENT_TEXT_INPUT;
    original.window = recordedWindow.get();
    original.text = "Recorded \"name\" \\ \xC3\xA9";
    ASSERT_TRUE(EventTrace::isTraceable(&original));
    auto clone = EventTrace::cloneEvent(&original);
    const auto *text = dynamic_cast<const PlatformTextInputEvent *>(clone.get());
    ASSERT_NE(text, nullptr);
    EXPECT_NE(text, &original);
    original.text = "Changed after recording";
    original.window = nullptr;
    EXPECT_EQ(text->text, "Recorded \"name\" \\ \xC3\xA9");
    EXPECT_EQ(text->window, recordedWindow.get());
    EventTrace trace;
    trace.events.push_back(std::move(clone));
    const Blob encoded = EventTrace::toJsonBlob(trace);
    const Json json = Json::parse(encoded.str());
    EXPECT_EQ(json.at("trace"), Json::parse(R"json([
        {"type":"textInput", "text":"Recorded \"name\" \\ \u00e9"}
    ])json"));
    EventTrace replay = EventTrace::fromJsonBlob(encoded, replayWindow.get());
    ASSERT_EQ(replay.events.size(), 1u);
    const auto *replayed = dynamic_cast<const PlatformTextInputEvent *>(replay.events[0].get());
    ASSERT_NE(replayed, nullptr);
    EXPECT_EQ(replayed->text, "Recorded \"name\" \\ \xC3\xA9");
    EXPECT_EQ(replayed->window, replayWindow.get());
    EXPECT_NE(replayed->window, recordedWindow.get());
    EventTrace detached = EventTrace::fromJsonBlob(encoded, nullptr);
    ASSERT_EQ(detached.events.size(), 1u);
    const auto *detachedText = dynamic_cast<const PlatformTextInputEvent *>(detached.events[0].get());
    ASSERT_NE(detachedText, nullptr);
    EXPECT_EQ(detachedText->window, nullptr);
    EXPECT_EQ(detachedText->text, "Recorded \"name\" \\ \xC3\xA9");
}

UNIT_TEST(EventTrace, LegacyTraceLiteralRemainsByteCompatible) {
    // Complete canonical old-format bytes: no text event, new field, synthetic tick or version change is permitted.
    const std::string literal = R"json({
    "header": {
        "afterLoadRandomState": 17,
        "config": [
            {
                "key": "music_level",
                "section": "settings",
                "value": "0.5"
            }
        ],
        "endState": {
            "characters": [],
            "locationName": "end.blv",
            "partyPosition": {
                "x": 4,
                "y": 5,
                "z": 6
            }
        },
        "saveFileSize": 4096,
        "startState": {
            "characters": [],
            "locationName": "start.odm",
            "partyPosition": {
                "x": 1,
                "y": 2,
                "z": 3
            }
        }
    },
    "trace": [
        {
            "randomState": 7,
            "tickCount": 1234567890123,
            "type": "paint"
        },
        {
            "isAutoRepeat": false,
            "key": "A",
            "mods": "shift",
            "type": "keyPress"
        },
        {
            "isAutoRepeat": false,
            "key": "A",
            "mods": "shift",
            "type": "keyRelease"
        },
        {
            "button": "left",
            "buttons": "left",
            "isDoubleClick": false,
            "pos": {
                "x": 7,
                "y": 9
            },
            "type": "mouseButtonPress"
        },
        {
            "button": "left",
            "buttons": "none",
            "isDoubleClick": false,
            "pos": {
                "x": 8,
                "y": 10
            },
            "type": "mouseButtonRelease"
        },
        {
            "button": "none",
            "buttons": "none",
            "isDoubleClick": false,
            "pos": {
                "x": 9,
                "y": 11
            },
            "type": "mouseMove"
        },
        {
            "angleDelta": {
                "x": 0,
                "y": 120
            },
            "type": "mouseWheel"
        },
        {
            "pos": {
                "x": 10,
                "y": 20
            },
            "type": "windowMove"
        },
        {
            "size": {
                "h": 480,
                "w": 640
            },
            "type": "windowResize"
        },
        {
            "type": "windowActivate"
        },
        {
            "type": "windowDeactivate"
        },
        {
            "type": "windowCloseRequest"
        },
        {
            "randomState": 9,
            "tickCount": 1234567890139,
            "type": "paint"
        }
    ]
})json";
    NullPlatform platform(NullPlatformOptions{});
    auto window = platform.createWindow();
    EventTrace trace = EventTrace::fromJsonBlob(Blob::fromString(literal), window.get());
    ASSERT_EQ(trace.events.size(), 13u);
    int windows = 0;
    int paints = 0;
    for (const auto &event : trace.events) {
        EXPECT_TRUE(EventTrace::isTraceable(event.get()));
        if (const auto *bound = dynamic_cast<const PlatformWindowEvent *>(event.get())) {
            ++windows;
            EXPECT_EQ(bound->window, window.get());
        }
        if (event->type == EVENT_PAINT)
            ++paints;
    }
    EXPECT_EQ(windows, 11);
    EXPECT_EQ(paints, 2);
    const Blob encoded = EventTrace::toJsonBlob(trace);
    EXPECT_EQ(encoded.str(), literal);
    EXPECT_EQ(EventTrace::normalizeJson(literal + "\r\n\r\n"), literal);
}

UNIT_TEST(EventTrace, UnsupportedEventsRemainUntraceable) {
    PlatformGamepadEvent gamepad;
    gamepad.type = EVENT_GAMEPAD_CONNECTED;
    EXPECT_FALSE(EventTrace::isTraceable(&gamepad));
    gamepad.type = EVENT_GAMEPAD_DISCONNECTED;
    EXPECT_FALSE(EventTrace::isTraceable(&gamepad));
    PlatformGamepadKeyEvent key;
    key.type = EVENT_GAMEPAD_KEY_PRESS;
    EXPECT_FALSE(EventTrace::isTraceable(&key));
    key.type = EVENT_GAMEPAD_KEY_RELEASE;
    EXPECT_FALSE(EventTrace::isTraceable(&key));
    PlatformGamepadAxisEvent axis;
    axis.type = EVENT_GAMEPAD_AXIS;
    EXPECT_FALSE(EventTrace::isTraceable(&axis));
    PlatformNativeEvent native;
    native.type = EVENT_NATIVE;
    EXPECT_FALSE(EventTrace::isTraceable(&native));
}
