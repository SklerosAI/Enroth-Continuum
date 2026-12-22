#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MapNoteTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8MapNotes.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace {
std::unique_ptr<MM8StagedSession> savedNotes(std::string_view name) {
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("Map-note continuation requires its primary ordinary file");
    return std::move(candidate->session);
}

template<class Delta>
std::vector<uint8_t> noteBytes(const Delta &delta) {
    std::vector<uint8_t> bytes(mm8::MapNotes::kSize);
    static_assert(sizeof(delta.mapNotes) == mm8::MapNotes::kCapacity * mm8::MapNotes::kRecordSize);
    memcpy(bytes.data(), delta.mapNotes.data(), sizeof(delta.mapNotes));
    if (!delta.mapNoteCount)
        throw Exception("Map-note proof needs its explicit retained native count");
    memcpy(bytes.data() + sizeof(delta.mapNotes), &*delta.mapNoteCount, sizeof(int32_t));
    return bytes;
}

std::vector<uint8_t> packetNotes(const MM8StagedSession &session, bool indoor) {
    const auto &resources = engine->_mm8SessionResources->view();
    if (indoor) {
        auto base = std::make_unique<IndoorLocation_MM8>();
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorBase(resources.originalGames.read("d05.blv"), base.get());
        decodeMM8IndoorDelta(session.mapDeltas().at("d05.dlv"), *base, delta.get());
        return noteBytes(*delta);
    }
    auto base = std::make_unique<OutdoorLocation_MM8>();
    auto delta = std::make_unique<OutdoorDelta_MM8>();
    decodeMM8OutdoorBase(resources.originalGames.read("out01.odm"), base.get());
    decodeMM8OutdoorDelta(session.mapDeltas().at("out01.ddm"), *base, delta.get());
    return noteBytes(*delta);
}

void hop(EngineController &game, bool indoor) {
    // A declared map-transaction/placement fixture exercises real autosave/parking. It is not an authored-access claim.
    game.runGameRoutine([&] {
        const Vec3f position = indoor ? Vec3f(-3008, -1696, 2464) : Vec3f(10123, 4488, 736);
        const MapId target = pMapTable->GetMapInfo(indoor ? "d05.blv" : "out01.odm");
        startMapTransition(MapDestination(target, PartyPlacement(position, 0, 0, 0)));
        onMapLeave();
    });
    game.skipLoadingScreen();
    game.tick(2);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(uCurrentlyLoadedLevelType, indoor ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void loadNotesProfile(EngineController &game, std::string_view name, bool indoor) {
    bool observed = false;
    mm8::testing::setRestorePreEventCheckpoint([&] {
        observed = true;
        EXPECT_EQ(uCurrentlyLoadedLevelType, indoor ? LEVEL_INDOOR : LEVEL_OUTDOOR);
        // The original world builder discards the saved cache before admitting destination geometry.
        EXPECT_EQ(pParty->floor_face_id, indoor ? 0 : -1);
        if (indoor)
            EXPECT_FALSE(pIndoor->faces.empty()); // Zero is an admitted native indoor comparison seed.
    });
    ScopeGuard clear([] { mm8::testing::setRestorePreEventCheckpoint({}); });
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, name));
    EXPECT_TRUE(observed);
}

constexpr Pointi notePoint = {300, 230}; // A spot on the island's widest map page.

void rightClick(EngineController &game, Pointi point) {
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
}

bool drawsPinAt(const TestMultiTape<DrawnQuad> &quads, Pointi point) {
    return quads.flatten().contains([point](const DrawnQuad &quad) {
        return quad.texture == "map-pin" && Recti(quad.position, Sizei(10, 10)).contains(point);
    });
}

void expectNote(std::span<const uint8_t> bytes, std::string_view text) {
    const mm8::MapNotes notes(bytes);
    EXPECT_EQ(notes.count(), 1);
    EXPECT_TRUE(notes.at(0).active);
    EXPECT_EQ(notes.at(0).id, 0);
    EXPECT_EQ(notes.at(0).text, text);
}
} // namespace

GAME_TEST(MM8MapNotesProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    map_note_test::addAtCenter(game, "outside");
    const auto outdoor = map_note_test::liveBytes();
    expectNote(outdoor, "outside");
    hop(game, true);
    map_note_test::addAtCenter(game, "inside");
    const auto indoor = map_note_test::liveBytes();
    expectNote(indoor, "inside");
    saveClassProfile(game, true);
    const auto saved = savedNotes("save000.mm8");
    EXPECT_TRUE(saved->indoors());
    EXPECT_EQ(packetNotes(*saved, false), outdoor);
    EXPECT_EQ(packetNotes(*saved, true), indoor);
    EXPECT_EQ(map_note_test::liveBytes(), indoor);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MapNotesProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto initial = savedNotes("save000.mm8");
    const auto outdoor = packetNotes(*initial, false);
    const auto indoor = packetNotes(*initial, true);
    loadNotesProfile(game, "save000.mm8", true);
    EXPECT_EQ(map_note_test::liveBytes(), indoor);
    map_note_test::open(game);
    const auto oldIndoor = mm8::MapNotes(indoor).at(0);
    viewparams->sViewCenterX = oldIndoor.x;
    viewparams->sViewCenterY = oldIndoor.y;
    viewparams->uMapBookMapZoom = 1536; // Explicit viewport fixture keeps the existing pin at the click point.
    game.tick();
    map_note_test::begin(game);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "inside");
    map_note_test::text(game, "inside edited");
    map_note_test::save(game);
    map_note_test::close(game);
    const auto edited = map_note_test::liveBytes();
    expectNote(edited, "inside edited");
    hop(game, false);
    EXPECT_EQ(map_note_test::liveBytes(), outdoor);
    map_note_test::open(game);
    // The retained note is at the opening center. Recenter using its native retained coordinates, not a new note.
    const auto old = mm8::MapNotes(outdoor).at(0);
    viewparams->sViewCenterX = old.x;
    viewparams->sViewCenterY = old.y;
    viewparams->uMapBookMapZoom = 1536; // Explicit viewport fixture, no mutation of the retained note.
    game.tick();
    map_note_test::begin(game);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "outside");
    game.pressGuiButton("MapBook_NoteDelete");
    game.tick();
    map_note_test::close(game);
    const auto deleted = map_note_test::liveBytes();
    EXPECT_EQ(mm8::MapNotes(deleted).count(), 0);
    EXPECT_FALSE(mm8::MapNotes(deleted).at(0).active);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = savedNotes("quicksave0.mm8");
    EXPECT_FALSE(quick->indoors());
    EXPECT_EQ(packetNotes(*quick, false), deleted);
    EXPECT_EQ(packetNotes(*quick, true), edited);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8MapNotesProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto saved = savedNotes("quicksave0.mm8");
    const auto outdoor = packetNotes(*saved, false);
    const auto indoor = packetNotes(*saved, true);
    loadNotesProfile(game, "quicksave0.mm8", false);
    EXPECT_EQ(map_note_test::liveBytes(), outdoor);
    EXPECT_EQ(mm8::MapNotes(outdoor).count(), 0);
    expectNote(indoor, "inside edited");
    // Inspect the parked map through detached ordinary-file admission. Loading must not restore the deleted note
    // or mutate either retained primary just because the map book was opened.
    map_note_test::open(game);
    map_note_test::close(game);
    EXPECT_EQ(map_note_test::liveBytes(), outdoor);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8MapNoteEditProfile, DISABLED_WriteProfile) {
    // A note written on the island's map shows its pin and, on a right click, its text. An ordinary save keeps it.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    auto boxes = tapes.messageBoxes();
    auto quads = tapes.hudQuads();
    map_note_test::open(game);
    map_note_test::begin(game, notePoint);
    map_note_test::text(game, "Camp");
    map_note_test::save(game);
    test.startTaping();
    rightClick(game, notePoint);
    test.stopTaping();
    map_note_test::close(game);
    saveClassProfile(game, true);
    EXPECT_EQ(boxes.flatten(), tape("Camp"));
    EXPECT_TRUE(drawsPinAt(quads, notePoint));
}

GAME_TEST(MM8MapNoteEditProfile, DISABLED_EditProfile) {
    // A fresh process loads the save. The map book shows the note's pin and text, its editor opens with the text, and
    // the edited note goes into a quick save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    auto boxes = tapes.messageBoxes();
    auto quads = tapes.hudQuads();
    auto texts = tapes.drawnTexts();
    loadClassProfile(game, "save000.mm8");
    test.startTaping();
    map_note_test::open(game);
    rightClick(game, notePoint);
    map_note_test::begin(game, notePoint);
    map_note_test::text(game, "Camp by the well");
    map_note_test::save(game);
    map_note_test::close(game);
    test.stopTaping();
    EXPECT_EQ(boxes.flatten(), tape("Camp"));
    EXPECT_TRUE(drawsPinAt(quads, notePoint));
    EXPECT_TRUE(texts.flatten().contains([](const DrawnText &text) { return text.text == "Camp" && text.position == Pointi(107, 410); })); // The editor's text field.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int i = 0; i < 32 && !ufs->exists("saves/quicksave0.mm8"); ++i)
        game.tick(); // The game writes the quick save.
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MapNoteEditProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the quick save, and the map book shows the edited note where the first one was.
    ASSERT_TRUE(mm8::startupSessionProfile());
    auto boxes = tapes.messageBoxes();
    auto quads = tapes.hudQuads();
    loadClassProfile(game, "quicksave0.mm8");
    test.startTaping();
    map_note_test::open(game);
    rightClick(game, notePoint);
    map_note_test::close(game);
    test.stopTaping();
    EXPECT_EQ(boxes.flatten(), tape("Camp by the well"));
    EXPECT_TRUE(drawsPinAt(quads, notePoint));
}
