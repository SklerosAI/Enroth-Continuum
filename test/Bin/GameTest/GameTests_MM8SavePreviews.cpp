#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <iterator>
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
#include "Application/GameConfig.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/MM8SaveLoadMenu.h"
#include "GUI/UI/UISaveLoad.h"
#include "Library/Color/ColorTable.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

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
constexpr std::array<int, 10> panelRowY = {207, 231, 254, 278, 301, 325, 349, 372, 396, 419};

void pressPanelButton(EngineController &game, std::string_view id) {
    game.pressGuiButton(id);
    game.tick(2); // Menu dispatch occurs after Present, where the controller yields.
}

void openPanel(EngineController &game, bool saving) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton(saving ? "GameMenu_SaveGame" : "GameMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, saving ? SCREEN_SAVEGAME : SCREEN_LOADGAME);
}

void closePanel(EngineController &game, bool saving) {
    game.pressGuiButton(saving ? "SaveMenu_Cancel" : "LoadMenu_Cancel");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void saveThroughPanel(EngineController &game, PlatformKey name) {
    ASSERT_NO_FATAL_FAILURE(openPanel(game, true));
    pressPanelButton(game, "SaveMenu_Slot0");
    ASSERT_TRUE(saveLoadMenu()->selectedSlot().fileName.empty()); // The new save row.
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    game.pressAndReleaseKey(name);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

AccessibleVector<DrawnText> rowsOf(const AccessibleVector<DrawnText> &frame) {
    return frame.filter([](const DrawnText &text) { return text.position.x == 78 && std::ranges::contains(panelRowY, text.position.y); });
}

AccessibleVector<DrawnText> rows(std::initializer_list<std::string> names, int selected) {
    AccessibleVector<DrawnText> result;
    for (const std::string &name : names) {
        const int row = static_cast<int>(result.size());
        result.push_back(DrawnText{name, row == selected ? colorTable.LaserLemon : colorTable.White, {78, panelRowY[row]}});
    }
    return result;
}

template<class T>
using Frames = AccessibleVector<AccessibleVector<T>>;

class PanelTapes {
 public:
    explicit PanelTapes(CommonTapeRecorder &tapes) : _drawn(tapes.drawnTexts()), _titles(tapes.titleLines()), _quads(tapes.hudQuads()) {}

    struct Taken {
        Frames<DrawnText> drawn;
        Frames<DrawnLine> titles;
        Frames<DrawnQuad> quads;
    };

    Taken take() {
        return {takeFrom(_drawn, &_drawnTaken), takeFrom(_titles, &_titlesTaken), takeFrom(_quads, &_quadsTaken)};
    }

 private:
    template<class T>
    static Frames<T> takeFrom(const TestMultiTape<T> &tape, size_t *taken) {
        Frames<T> result(std::next(tape.begin(), static_cast<std::ptrdiff_t>(*taken)), tape.end());
        *taken = tape.size();
        return result;
    }

    TestMultiTape<DrawnText> _drawn; // The recorder allows one tape per engine call in a test, so the panel blocks share these.
    TestMultiTape<DrawnLine> _titles;
    TestMultiTape<DrawnQuad> _quads;
    size_t _drawnTaken = 0;
    size_t _titlesTaken = 0;
    size_t _quadsTaken = 0;
};

Frames<DrawnText> shownRows(const Frames<DrawnText> &drawn) {
    return drawn.map(rowsOf).filter([](const AccessibleVector<DrawnText> &frame) { return !frame.empty(); }).unique();
}

AccessibleVector<int> thumbY(const Frames<DrawnQuad> &quads) {
    return quads.map([](const AccessibleVector<DrawnQuad> &frame) {
        const auto thumb = std::ranges::find(frame, "but_thum", &DrawnQuad::texture);
        return thumb == frame.end() ? -1 : thumb->position.y;
    }).filter([](int y) { return y != -1; }).unique();
}

void expectPanelImages(const Frames<DrawnQuad> &quads, bool saving) {
    const auto drawn = quads.flatten();
    for (const DrawnQuad &quad : {DrawnQuad{"lsave640", {0, 0}}, DrawnQuad{saving ? "bt_sageu" : "bt_loagu", {79, 142}},
                                  DrawnQuad{saving ? "bt_saveu" : "bt_loadu", {345, 384}}, DrawnQuad{"bt_cnclu", {459, 384}},
                                  DrawnQuad{"ar_up_up", {283, 208}}, DrawnQuad{"ar_dn_up", {283, 418}}})
        EXPECT_TRUE(drawn.contains(quad)) << quad.texture;
}

void expectSlotHeader(const Frames<DrawnLine> &titles, const Frames<DrawnQuad> &quads) {
    const std::string &island = pMapTable->pInfos[pMapTable->GetMapInfo("out01.odm")].name;
    const auto lines = titles.flatten();
    EXPECT_TRUE(lines.contains([&](const DrawnLine &line) { return line.text == island && line.position.y == 153; }));
    EXPECT_TRUE(lines.contains([](const DrawnLine &line) { return !line.text.empty() && line.position.y == 310; })); // Weekday and time.
    EXPECT_TRUE(lines.contains([](const DrawnLine &line) { return line.text.ends_with(" 1172") && line.position.y > 310; }));
    EXPECT_TRUE(quads.flatten().contains(DrawnQuad{"", {324, 200}})); // The save's preview image.
}
} // namespace

static double matchingShare(const RgbaImage &a, const RgbaImage &b) {
    // Share of pixels whose channels differ by at most two levels between two draws of one paused scene.
    if (a.size() != b.size())
        return 0;
    const auto close = [](uint8_t l, uint8_t r) { return std::abs(int(l) - int(r)) <= 2; };
    int matching = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            matching += close(a[y][x].r, b[y][x].r) && close(a[y][x].g, b[y][x].g) && close(a[y][x].b, b[y][x].b);
    return static_cast<double>(matching) / (a.width() * a.height());
}

GAME_TEST(MM8SavePreviews, DISABLED_PanelRowsHeadersAndScrolling) {
    // The native save and load panels list, label, scroll and preview every slot a player can make.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_FALSE(ufs->exists("saves/autosave.mm8"));
    PanelTapes panel(tapes);

    const auto screens = tapes.screen();
    const auto menus = tapes.custom([] { return GetCurrentMenuID(); });
    auto &fix = engine->config->gameplay.FixMM8SaveMenuHover;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        test.startTaping();
        game.tick();
        game.pressGuiButton("MainMenu_LoadGame");
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
        game.moveMouse({396, 400});
        game.tick();
        game.pressButton(BUTTON_LEFT);
        game.tick();
        game.releaseButton(BUTTON_LEFT);
        game.tick();
        game.pressGuiButton("LoadMenu_Cancel");
        game.tick(2); // The pressed Cancel queues Escape as it draws, and the next update leaves the panel.
        test.stopTaping();
        const auto [drawn, titles, quads] = panel.take();
        EXPECT_TRUE(shownRows(drawn).empty());
        const std::string &island = pMapTable->pInfos[pMapTable->GetMapInfo("out01.odm")].name;
        EXPECT_FALSE(titles.flatten().contains([&](const DrawnLine &line) { return line.text == island || line.text.ends_with(" 1172"); }));
        EXPECT_FALSE(quads.flatten().contains(DrawnQuad{"", {324, 200}}));
        EXPECT_EQ(quads.flatten().contains(DrawnQuad{"bt_loadh", {345, 384}}), fixed);
        EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{"bt_loadd", {345, 384}}));
        expectPanelImages(quads, false);
        EXPECT_EQ(thumbY(quads), tape(225));
    }
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_LOADGAME, SCREEN_GAME, SCREEN_LOADGAME, SCREEN_GAME));
    EXPECT_EQ(menus, tape(MENU_MAIN, MENU_SAVELOAD, MENU_MAIN, MENU_SAVELOAD, MENU_MAIN));

    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    for (PlatformKey name : {PlatformKey::KEY_B, PlatformKey::KEY_C, PlatformKey::KEY_D, PlatformKey::KEY_E, PlatformKey::KEY_F,
                             PlatformKey::KEY_G, PlatformKey::KEY_H, PlatformKey::KEY_I, PlatformKey::KEY_J, PlatformKey::KEY_K})
        ASSERT_NO_FATAL_FAILURE(saveThroughPanel(game, name));

    ASSERT_EQ(readPreviewSave("autosave.mm8")->header().title(), localization->str(LSTR_AUTOSAVE));

    const std::string autosave = "a-current";
    const std::string quicksave = "q-current";
    auto *resources = engine->resources();
    std::string global(resources->eventsData("global.txt").str());
    const auto changeLabel = [&](LstrId id, std::string_view label) {
        const std::string prefix = fmt::format("\r\n{}\t", std::to_underlying(id));
        const size_t row = global.find(prefix);
        ASSERT_NE(row, std::string::npos);
        const size_t begin = row + prefix.size();
        const size_t end = global.find("\r\n", begin);
        ASSERT_NE(end, std::string::npos);
        global.replace(begin, end - begin, label);
    };
    ASSERT_NO_FATAL_FAILURE(changeLabel(LSTR_AUTOSAVE, autosave));
    ASSERT_NO_FATAL_FAILURE(changeLabel(LSTR_MM8_QUICKSAVE, "q-earlier"));
    Localization currentLocale;
    const auto useLocale = [&] {
        currentLocale.initialize(GameTitle::MM8, global, resources->eventsData("class.txt").str(),
                                 resources->eventsData("skilldes.txt").str(), resources->eventsData("stats.txt").str());
    };
    useLocale();
    auto *previousLocale = localization;
    localization = &currentLocale;
    MM_AT_SCOPE_EXIT(localization = previousLocale);

    auto &quicksaveName = engine->config->gameplay.FixMM8LocalizedQuicksaveName;
    const bool oldQuicksaveName = quicksaveName.value();
    MM_AT_SCOPE_EXIT(quicksaveName.setValue(oldQuicksaveName));
    const std::string legacyQuicksave = localization->str(LSTR_QUICKSAVE);
    ASSERT_NE(legacyQuicksave, "q-earlier");
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        quicksaveName.setValue(fixed);
        engine->config->gameplay.QuickSavesCount.setValue(4);
        auto savedTitle = tapes.custom([] {
            return ufs->exists("saves/quicksave0.mm8") ? std::string(readPreviewSave("quicksave0.mm8")->header().title()) : std::string();
        });
        const std::string expectedTitle = fixed ? "q-earlier" : legacyQuicksave;
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        test.stopTaping();
        EXPECT_EQ(savedTitle, tape(fixed ? legacyQuicksave : std::string(), expectedTitle));
        panel.take();

        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(openPanel(game, false));
        ASSERT_NO_FATAL_FAILURE(closePanel(game, false));
        test.stopTaping();
        EXPECT_TRUE(shownRows(panel.take().drawn).flatten().contains([&](const DrawnText &line) { return line.text == expectedTitle; }));
    }

    ASSERT_NO_FATAL_FAILURE(changeLabel(LSTR_MM8_QUICKSAVE, quicksave));
    useLocale();
    const std::string newSave = localization->str(LSTR_NEW_SAVE);

    {
        // The save panel leaves autosave and quicksave out and starts on its new save row.
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(openPanel(game, true));
        pressPanelButton(game, "SaveMenu_Down");
        pressPanelButton(game, "SaveMenu_Down");
        pressPanelButton(game, "SaveMenu_Up");
        pressPanelButton(game, "SaveMenu_Slot1");
        ASSERT_NO_FATAL_FAILURE(closePanel(game, true));
        test.stopTaping();
        const auto [drawn, titles, quads] = panel.take();
        EXPECT_EQ(shownRows(drawn), tape(rows({newSave, "b", "c", "d", "e", "f", "g", "h", "i", "j"}, 0),
                                         rows({"b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}, -1),
                                         rows({newSave, "b", "c", "d", "e", "f", "g", "h", "i", "j"}, 0),
                                         rows({newSave, "b", "c", "d", "e", "f", "g", "h", "i", "j"}, 1)));
        EXPECT_EQ(thumbY(quads), tape(225, 401, 225));
        expectPanelImages(quads, true);
        expectSlotHeader(titles, quads);
    }

    {
        // The load panel opens on the quicksave just made, and its arrows and bar scroll the twelve slots.
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(openPanel(game, false));
        pressPanelButton(game, "LoadMenu_Up");
        pressPanelButton(game, "LoadMenu_Up");
        pressPanelButton(game, "LoadMenu_Up");
        pressPanelButton(game, "LoadMenu_Slot0");
        pressPanelButton(game, "LoadMenu_Scroll");
        pressPanelButton(game, "LoadMenu_Down");
        pressPanelButton(game, "LoadMenu_Down");
        ASSERT_NO_FATAL_FAILURE(closePanel(game, false));
        test.stopTaping();
        const auto [drawn, titles, quads] = panel.take();
        EXPECT_EQ(shownRows(drawn), tape(rows({"c", "d", "e", "f", "g", "h", "i", "j", "k", quicksave}, 9),
                                         rows({"b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}, -1),
                                         rows({autosave, "b", "c", "d", "e", "f", "g", "h", "i", "j"}, -1),
                                         rows({autosave, "b", "c", "d", "e", "f", "g", "h", "i", "j"}, 0),
                                         rows({"b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}, -1),
                                         rows({"c", "d", "e", "f", "g", "h", "i", "j", "k", quicksave}, -1)));
        EXPECT_EQ(thumbY(quads), tape(401, 313, 225, 313, 401));
        expectPanelImages(quads, false);
        expectSlotHeader(titles, quads);
    }
}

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

GAME_TEST(MM8SavePreviews, DISABLED_ScreenshotKeepsTheViewProportions) {
    // The save preview squeezed the whole view into its frame, so the picture in the Load panel came out squashed.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8SaveScreenshots.setValue(true));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    // Looking down at the cooled lava of Dagger Wound Island, the view shows no sky or water, which move in real time.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(16640, -19200, 256), 0, -45);
    for (const auto &[fixed, key, title] : {std::tuple(true, PlatformKey::KEY_B, "b"), std::tuple(false, PlatformKey::KEY_C, "c")}) {
        SCOPED_TRACE(fixed);
        config.FixMM8SaveScreenshots.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(openPanel(game, true));
        pressPanelButton(game, "SaveMenu_Slot0");
        ASSERT_TRUE(saveLoadMenu()->selectedSlot().fileName.empty()); // The new save row.
        RgbaImage view;
        RgbaImage squeezed;
        game.runGameRoutine([&] {
            view = render->MakeViewportScreenshot(pViewport.w, pViewport.h);
            squeezed = render->MakeViewportScreenshot(MM8_SAVE_THUMBNAIL_SIZE.w, MM8_SAVE_THUMBNAIL_SIZE.h);
        });
        const RgbaImage kept = cropMM8SaveThumbnail(view); // The middle of the view at the view's own proportions.
        game.pressGuiButton("SaveMenu_Save");
        game.tick(3);
        game.pressAndReleaseKey(key);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(8);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_NO_FATAL_FAILURE(openPanel(game, false));
        const auto &slots = saveLoadMenu()->slots();
        const auto found = std::ranges::find_if(slots, [&](const SavegameSlot &slot) { return slot.header.name == title; });
        ASSERT_NE(found, slots.end());
        pressPanelButton(game, fmt::format("LoadMenu_Slot{}", found - slots.begin()));
        ASSERT_NE(saveLoadMenu()->selectedSlot().thumbnail, nullptr);
        const RgbaImage &preview = saveLoadMenu()->selectedSlot().thumbnail->rgba();
        const double asKept = matchingShare(preview, kept);
        const double asSqueezed = matchingShare(preview, squeezed);
        EXPECT_GT(fixed ? asKept : asSqueezed, 0.95);
        EXPECT_GT(fixed ? asKept : asSqueezed, fixed ? asSqueezed : asKept);
        ASSERT_NO_FATAL_FAILURE(closePanel(game, false));
    }
}
