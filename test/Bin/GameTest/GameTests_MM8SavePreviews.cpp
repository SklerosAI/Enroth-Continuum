#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <span>
#include <memory>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/MM8SaveLoadMenu.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"

namespace {
auto nativeItemOwners() {
    using Owner = std::tuple<MM8ItemRecord, InventoryZone, Recti, ItemSlot>;
    std::map<std::pair<int, int>, Owner> result;
    const auto context = mm8::liveInventoryContext();
    const auto record = [&](const Item &item) {
        return item.mm8RawRecord ? captureMM8WorldItem(item, context) : captureMM8DefaultNullItem(item);
    };
    result.emplace(std::pair(-1, -1), Owner{record(pParty->pPickedItem), INVENTORY_ZONE_INVALID, Recti(), ITEM_SLOT_INVALID});
    int roster = 0;
    for (const Character &body : pParty->pCharacters.roster()) {
        for (const auto entry : body.inventory.entries())
            result.emplace(std::pair(roster, entry.index()), Owner{record(*entry), entry.zone(), entry.geometry(), entry.slot()});
        ++roster;
    }
    return result;
}

std::unique_ptr<MM8StagedSession> readPreviewSave(std::string_view name) {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("Save preview control requires its admitted disposable profile");
    auto saved = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
    if (!saved || saved->fromBackup)
        throw Exception("Save preview control requires its valid primary gameplay slot");
    return std::move(saved->session);
}

MM8SaveEnvelope copyPacket(const MM8SaveEnvelope &original) {
    Blob bytes;
    serialize(original, &bytes);
    MM8SaveEnvelope result;
    deserialize(bytes, &result);
    return result;
}

void writePreviewFixture(std::string_view slot, MM8SaveEnvelope packet) {
    Blob bytes;
    serialize(packet, &bytes);
    mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
        std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), engine->_mm8SessionResources->view());
}

void expectPreview(std::string_view slot) {
    const auto saved = readPreviewSave(slot);
    EXPECT_EQ(decodeMM8SaveThumbnail(saved->originalPacket().read(MM8_SAVE_THUMBNAIL_ENTRY)).size(), Sizei(260, 160));
}

void expectMenuPreviews(bool upgraded) {
    auto slots = mm8LoadMenuSlots();
    ASSERT_EQ(slots.size(), 4u); // Invalid/missing presentation images must not reject valid gameplay slots.
    for (std::string_view name : {"save000.mm8", "quicksave0.mm8", "quicksave1.mm8", "autosave.mm8"}) {
        const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
        ASSERT_NE(found, slots.end());
        const bool expected = name == "save000.mm8" || (upgraded && name == "quicksave0.mm8");
        EXPECT_EQ(static_cast<bool>(found->thumbnail), expected) << name;
        if (expected) {
            const auto saved = readPreviewSave(name);
            const auto pixels = decodeMM8SaveThumbnail(saved->originalPacket().read(MM8_SAVE_THUMBNAIL_ENTRY));
            ASSERT_EQ(found->thumbnail->size(), pixels.size());
            EXPECT_TRUE(std::ranges::equal(found->thumbnail->rgba().pixels(), pixels.pixels()));
        }
    }
}

void writePreviewProfile(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true)); // Real paused Save input, never injected presentation slots.
    ASSERT_NO_FATAL_FAILURE(expectPreview("save000.mm8"));
    engine->config->gameplay.QuickSavesCount.setValue(4); // Declared slot selection: the next ordinary F5 writes slot0.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_NO_FATAL_FAILURE(expectPreview("quicksave0.mm8"));
    game.runGameRoutine([] {
        const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto time = pParty->GetPlayingTime();
        const auto position = pParty->pos;
        const auto gold = pParty->uNumGold;
        const auto artifacts = pParty->mm8GeneratedArtifacts;
        const auto items = nativeItemOwners();
        const auto maps = captureMM8MapDeltas(time);
        autoSave(); // The native departing-world boundary parks maps only after the save has captured them.
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->pos, position);
        EXPECT_EQ(pParty->uNumGold, gold);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
        EXPECT_EQ(nativeItemOwners(), items);
        const auto after = captureMM8MapDeltas(time);
        ASSERT_EQ(after.size(), maps.size());
        for (const auto &[name, bytes] : maps)
            EXPECT_EQ(after.at(name).str(), bytes.str()) << name;
    });
    ASSERT_NO_FATAL_FAILURE(expectPreview("autosave.mm8"));
    // Explicit legacy/import presentation fixtures derived from a genuine complete gameplay packet. They use
    // only disposable allowed slots; the production UI save above remains the independently rendered source.
    game.runGameRoutine([] {
        auto legacy = readPreviewSave("quicksave0.mm8");
        auto packet = copyPacket(legacy->originalPacket());
        packet.removeOwnedOptional(MM8_SAVE_THUMBNAIL_ENTRY, MM8SaveOutputPolicy::PORT_SESSION);
        writePreviewFixture("quicksave0.mm8", std::move(packet));
        auto corrupt = readPreviewSave("save000.mm8");
        auto bad = copyPacket(corrupt->originalPacket());
        bad.upsert(MM8_SAVE_THUMBNAIL_ENTRY, Blob::fromString("invalid optional PCX"), MM8SaveOutputPolicy::PORT_SESSION);
        writePreviewFixture("quicksave1.mm8", std::move(bad));
        auto oversized = readPreviewSave("autosave.mm8");
        auto large = copyPacket(oversized->originalPacket());
        std::string header(large.read(MM8_SAVE_THUMBNAIL_ENTRY).str().substr(0, 128));
        header[8] = '\xFE';
        header[9] = '\x7F'; // Small bounded bytes, implausible width; no giant image allocation.
        large.upsert(MM8_SAVE_THUMBNAIL_ENTRY, Blob::fromString(std::move(header)), MM8SaveOutputPolicy::PORT_SESSION);
        writePreviewFixture("autosave.mm8", std::move(large));
        ASSERT_NO_FATAL_FAILURE(expectMenuPreviews(false));
    });
}

void openPreviewMenu(EngineController &game, bool saving) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton(saving ? "GameMenu_SaveGame" : "GameMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, saving ? SCREEN_SAVEGAME : SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("{}Menu_Slot{}", saving ? "Save" : "Load", found - slots.begin()));
    game.tick(2); // Menu dispatch occurs after Present, where the controller yields.
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    ASSERT_NE(saveLoadMenu()->selectedSlot().thumbnail, nullptr);
}

void capturePreviewMenu(EngineController &game, const char *stem, bool saving) {
    ASSERT_NO_FATAL_FAILURE(openPreviewMenu(game, saving));
    auto &image = *saveLoadMenu()->selectedSlot().thumbnail;
    const auto &pixels = image.rgba();
    ASSERT_EQ(pixels.size(), Sizei(260, 160));
    ASSERT_TRUE(std::ranges::any_of(pixels.pixels(), [&](Color color) { return color != pixels[0][0]; }));
    const std::string action = saving ? "SaveMenu_Save" : "LoadMenu_Load";
    const auto button = std::ranges::find(saveLoadMenu()->vButtons, action, &GUIButton::id);
    ASSERT_NE(button, saveLoadMenu()->vButtons.end());
    EXPECT_LE(200 + pixels.height(), (*button)->rect.y); // Native image ends360, action begins384.
    game.moveMouse({90, 210}); // Keep cursor out of the preview and its intentional native date overlay.
    game.tick();
    const auto frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    const auto difference = [](uint8_t a, uint8_t b) { return std::abs(int(a) - int(b)); };
    for (Pointi point : {Pointi(20, 20), Pointi(130, 70), Pointi(240, 100)}) {
        const Color expected = pixels[point.y][point.x];
        const Color actual = frame[200 + point.y][324 + point.x];
        EXPECT_LE(difference(actual.r, expected.r), 2);
        EXPECT_LE(difference(actual.g, expected.g), 2);
        EXPECT_LE(difference(actual.b, expected.b), 2);
    }
    const std::string path = fmt::format("{}-{}.png", stem, saving ? "save" : "load");
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    writeOffscreenCapture(path.c_str(), frame);
    game.pressGuiButton(saving ? "SaveMenu_Cancel" : "LoadMenu_Cancel");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}
} // namespace

GAME_TEST(MM8SavePreviews, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(writePreviewProfile(game));
}

GAME_TEST(MM8SavePreviews, DISABLED_ContinueProfile) {
    game.runGameRoutine([] { ASSERT_NO_FATAL_FAILURE(expectMenuPreviews(false)); });
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto bad = Blob::copy(ufs->read("saves/quicksave1.mm8"));
    const auto large = Blob::copy(ufs->read("saves/autosave.mm8"));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8")); // Image-free legacy primary, not its pictured backup.
    engine->config->gameplay.QuickSavesCount.setValue(4); // Declared slot selection: the next ordinary F5 writes slot0.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_NO_FATAL_FAILURE(expectPreview("quicksave0.mm8"));
    game.runGameRoutine([] { ASSERT_NO_FATAL_FAILURE(expectMenuPreviews(true)); });
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave1.mm8").str(), bad.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), large.str());
}

GAME_TEST(MM8SavePreviews, DISABLED_VerifyRetainedProfile) {
    game.runGameRoutine([] { ASSERT_NO_FATAL_FAILURE(expectMenuPreviews(true)); });
    const auto saved = readPreviewSave("quicksave0.mm8");
    const auto image = Blob::share(saved->originalPacket().read(MM8_SAVE_THUMBNAIL_ENTRY));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    EXPECT_EQ(readPreviewSave("quicksave0.mm8")->originalPacket().read(MM8_SAVE_THUMBNAIL_ENTRY).str(), image.str());
    EXPECT_EQ(pParty->uNumGold, saved->party().uNumGold);
}

GAME_TEST(MM8SavePreviews, DISABLED_CaptureNativeSavedMenus) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_SAVE_PREVIEW_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    ASSERT_NO_FATAL_FAILURE(writePreviewProfile(game));
    ASSERT_NO_FATAL_FAILURE(capturePreviewMenu(game, stem, true));
    ASSERT_NO_FATAL_FAILURE(capturePreviewMenu(game, stem, false));
}
