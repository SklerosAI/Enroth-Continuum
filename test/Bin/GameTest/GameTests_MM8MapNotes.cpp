#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8MapNoteTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8MapNotes.h"
#include "Engine/Party.h"
#include "GUI/UI/UIStatusBar.h"

GAME_TEST(MM8MapNotes, ActualInputAddsEditsCancelsAndDeletesWithoutPublishingDraftsOrLosingOpaqueBytes) {
    createClassProfileHero(game);
    auto &owner = map_note_test::liveBytes();
    ASSERT_EQ(mm8::MapNotes(owner).count(), 0);
    owner[1] = 0xA5; // Explicit native padding canary, never a granted note or outcome.
    const auto before = owner;
    map_note_test::open(game);
    const int centerX = viewparams->uMapBookMapZoom == 384 ? viewparams->indoor_center_x : viewparams->sViewCenterX;
    const int centerY = viewparams->uMapBookMapZoom == 384 ? viewparams->indoor_center_y : viewparams->sViewCenterY;
    map_note_test::begin(game);
    map_note_test::text(game, "first");
    EXPECT_EQ(owner, before);
    map_note_test::save(game);
    const mm8::MapNotes first(owner);
    ASSERT_EQ(first.count(), 1);
    EXPECT_EQ(first.at(0).text, "first");
    EXPECT_EQ(first.at(0).x, centerX);
    EXPECT_EQ(first.at(0).y, centerY);
    EXPECT_EQ(first.bytes()[1], 0xA5);
    map_note_test::begin(game);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "first");
    map_note_test::text(game, "cancelled");
    game.pressGuiButton("MapBook_NoteCancel");
    game.tick();
    EXPECT_EQ(owner, first.bytes());
    map_note_test::begin(game);
    map_note_test::text(game, "second");
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Native keyboard confirmation owns the same Save action.
    game.tick();
    const mm8::MapNotes second(owner);
    ASSERT_EQ(second.count(), 1);
    EXPECT_EQ(second.at(0).text, "second");
    EXPECT_EQ(second.at(0).x, centerX);
    EXPECT_EQ(second.at(0).y, centerY);
    EXPECT_EQ(second.bytes()[1], 0xA5);
    map_note_test::begin(game);
    map_note_test::text(game, "escaped");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_BOOKS);
    EXPECT_EQ(owner, second.bytes());
    map_note_test::begin(game);
    game.pressGuiButton("MapBook_NoteDelete");
    game.tick();
    const mm8::MapNotes removed(owner);
    EXPECT_EQ(removed.count(), 0);
    EXPECT_FALSE(removed.at(0).active);
    EXPECT_EQ(removed.at(0).x, std::numeric_limits<int16_t>::max());
    EXPECT_EQ(removed.at(0).y, std::numeric_limits<int16_t>::max());
    EXPECT_EQ(removed.at(0).id, 0);
    EXPECT_EQ(removed.bytes()[1], 0xA5);
    map_note_test::close(game);
}

GAME_TEST(MM8MapNotes, NativePickingChoosesTheLastOverlappingSlotAndStaleDraftsCannotOverwriteTheOwner) {
    createClassProfileHero(game);
    auto &owner = map_note_test::liveBytes();
    map_note_test::open(game);
    // The opened book clamps its view; the party's position is not necessarily at its screen center.
    const int centerX = viewparams->uMapBookMapZoom == 384 ? viewparams->indoor_center_x : viewparams->sViewCenterX;
    const int centerY = viewparams->uMapBookMapZoom == 384 ? viewparams->indoor_center_y : viewparams->sViewCenterY;
    mm8::MapNotes notes(owner);
    ASSERT_EQ(notes.add("authored", centerX, centerY, 7), 0);
    ASSERT_EQ(notes.add("top", centerX, centerY), 1);
    owner = notes.bytes(); // Declared overlapping/native-id fixture, not natural authored-note acquisition.
    map_note_test::begin(game);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "top");
    map_note_test::text(game, "stale");
    owner[1] ^= 0x80; // Explicit source-generation race after the editor acquires its snapshot.
    const auto concurrent = owner;
    map_note_test::save(game);
    EXPECT_EQ(owner, concurrent);
    map_note_test::begin(game);
    game.pressGuiButton("MapBook_NoteDelete");
    game.tick();
    ASSERT_EQ(mm8::MapNotes(owner).count(), 1);
    EXPECT_TRUE(mm8::MapNotes(owner).at(0).active);
    EXPECT_FALSE(mm8::MapNotes(owner).at(1).active);
    map_note_test::begin(game);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "authored");
    map_note_test::text(game, "edited");
    map_note_test::save(game);
    EXPECT_EQ(mm8::MapNotes(owner).at(0).id, 7);
    EXPECT_EQ(mm8::MapNotes(owner).at(0).text, "edited");
    const int32_t full = 100;
    memcpy(owner.data() + mm8::MapNotes::kCapacity * mm8::MapNotes::kRecordSize, &full, sizeof(full));
    const auto capacity = owner; // The native opener checks the maintained count, not a recomputed active tally.
    game.pressAndReleaseButton(BUTTON_LEFT, 283, 260);
    game.tick();
    EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
    EXPECT_EQ(owner, capacity);
    map_note_test::close(game);
}

GAME_TEST(MM8MapNotes, NativeTextInputStopsAt297BytesAndEmptySavedTextIsDistinctFromDeletion) {
    createClassProfileHero(game);
    map_note_test::open(game);
    map_note_test::begin(game);
    map_note_test::text(game, std::string(310, 'x'));
    ASSERT_EQ(keyboardInputHandler->GetTextInput().size(), 297);
    map_note_test::save(game);
    EXPECT_EQ(mm8::MapNotes(map_note_test::liveBytes()).at(0).text.size(), 297);
    map_note_test::begin(game);
    map_note_test::text(game, "");
    map_note_test::save(game);
    const mm8::MapNotes empty(map_note_test::liveBytes());
    EXPECT_EQ(empty.count(), 1);
    EXPECT_TRUE(empty.at(0).active);
    EXPECT_TRUE(empty.at(0).text.empty());
    map_note_test::close(game);
}

GAME_TEST(MM8MapNotes, NativeEditorRoutesCommittedTextAndNavigationOnlyToItsCurrentWindow) {
    createClassProfileHero(game);
    const auto original = map_note_test::liveBytes();
    ASSERT_NO_FATAL_FAILURE(map_note_test::open(game));
    ASSERT_NO_FATAL_FAILURE(map_note_test::begin(game));
    const auto post = [&](PlatformWindow *target, std::string value) {
        auto event = std::make_unique<PlatformTextInputEvent>();
        event->type = EVENT_TEXT_INPUT;
        event->window = target;
        event->text = std::move(value);
        game.postEvent(std::move(event));
        game.tick();
    };
    ASSERT_NO_FATAL_FAILURE(post(nullptr, "ignored"));
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty()); // Same platform-window admission remains required.
    ASSERT_NO_FATAL_FAILURE(map_note_test::text(game, "ac"));
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "ac");
    const auto zoom = viewparams->uMapBookMapZoom;
    const auto centerX = viewparams->sViewCenterX;
    const auto centerY = viewparams->sViewCenterY;
    for (auto key : {PlatformKey::KEY_HOME, PlatformKey::KEY_RIGHT}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    ASSERT_EQ(keyboardInputHandler->GetTextInputCursor(), 1u);
    ASSERT_NO_FATAL_FAILURE(map_note_test::text(game, "b", false));
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "abc");
    game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
    game.tick();
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "ac");
    game.pressAndReleaseKey(PlatformKey::KEY_END);
    game.tick();
    ASSERT_EQ(keyboardInputHandler->GetTextInputCursor(), 2u);
    ASSERT_NO_FATAL_FAILURE(post(application->window(), "\xc3\xa9\r\nZ"));
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "acZ"); // Keep the native printable-ASCII policy.
    EXPECT_EQ(viewparams->uMapBookMapZoom, zoom);
    EXPECT_EQ(viewparams->sViewCenterX, centerX);
    EXPECT_EQ(viewparams->sViewCenterY, centerY); // Text arrows do not also scroll the map.
    EXPECT_EQ(map_note_test::liveBytes(), original); // Input stays a draft until the native Save action.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
    EXPECT_FALSE(static_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get())->acceptsMM8NoteInput());
    ASSERT_NO_FATAL_FAILURE(post(application->window(), "retired"));
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty());
    EXPECT_EQ(map_note_test::liveBytes(), original);
    ASSERT_NO_FATAL_FAILURE(map_note_test::close(game));
}

GAME_TEST(MM8MapNotes, DISABLED_MapNoteEditorCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_MAP_NOTE_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    const auto capture = [&](std::string_view suffix) {
        const std::string destination = fmt::format("{}-{}.png", path, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(destination.c_str()));
        writeOffscreenCapture(destination.c_str(), drawOffscreenGameFrame(game, true));
    };
    createClassProfileHero(game);
    map_note_test::addAtCenter(game, "The island");
    map_note_test::open(game);
    capture("pin");
    map_note_test::begin(game);
    map_note_test::text(game, "An unfinished note");
    capture("editor");
    game.pressGuiButton("MapBook_NoteCancel");
    game.tick();
    capture("cancelled");
    EXPECT_EQ(mm8::MapNotes(map_note_test::liveBytes()).at(0).text, "The island");
}
