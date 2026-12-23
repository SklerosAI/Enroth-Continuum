#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6SaveThumbnailSection.h"
#include "Engine/MM6/MM6SessionSave.h"
#include "Engine/MM6/MM6V5SaveFields.h"
#include "Engine/Party.h"

#include "GUI/UI/UISaveLoad.h"

#include "Utility/ScopeGuard.h"

#include "OffscreenCaptureForTest.h"

static void startNewGameThroughInput(EngineController &game) {
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-thumbnails-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static std::vector<std::uint8_t> readSlot(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("Can't read the temporary save slot");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

static void writeSlot(const std::filesystem::path &path, const std::vector<std::uint8_t> &bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    if (!file)
        throw std::runtime_error("Can't replace the temporary save slot");
}

static int menuSlot(std::string_view name) {
    const auto &slots = saveLoadMenu()->slots();
    for (std::size_t i = 0; i < slots.size(); ++i)
        if (slots[i].fileName == name)
            return i;
    return -1;
}

static void saveThroughInput(EngineController &game, bool replace = false) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    int row = menuSlot(replace ? "save000.ec6" : "");
    ASSERT_GE(row, 0);
    if (!replace) {
        game.doubleClickGuiButton(fmt::format("SaveMenu_Slot{}", row));
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        game.tick();
    } else {
        game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row));
        game.tick();
    }
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
}

static void openLoadMenu(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
}

static void loadSelectedSlot(EngineController &game) {
    const int row = menuSlot("save000.ec6");
    ASSERT_GE(row, 0);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

static std::vector<std::uint8_t> menuThumbnail() {
    const int row = menuSlot("save000.ec6");
    if (row < 0 || !saveLoadMenu()->slots()[row].thumbnail)
        return {};
    GraphicsImage &thumbnail = *saveLoadMenu()->slots()[row].thumbnail;
    EXPECT_EQ(thumbnail.size(), Sizei(mm6::SAVE_THUMBNAIL_WIDTH, mm6::SAVE_THUMBNAIL_HEIGHT));
    std::vector<std::uint8_t> result;
    for (Color pixel : thumbnail.rgba().pixels()) {
        result.push_back(pixel.r);
        result.push_back(pixel.g);
        result.push_back(pixel.b);
        result.push_back(pixel.a);
    }
    return result;
}

GAME_TEST(MM6SaveThumbnails, V5AndV7PreviewsAndOlderSlotsLoadThroughInput) {
    // MM6 slots had no viewport preview.
    auto quadTape = tapes.hudQuads();
    for (bool heldItem : {false, true}) {
        SCOPED_TRACE(heldItem ? "v7" : "v5");
        const std::filesystem::path profile = createTempProfile();
        MM_AT_SCOPE_EXIT({
            game.runGameRoutine([] {
                mm6::disarmFirstMapManualSave();
                mm6::testing::setNativeProfileRootForTest({});
            });
            std::filesystem::remove_all(profile);
        });
        game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
        startNewGameThroughInput(game);
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto screenTape = tapes.screen();
        auto previewTape = tapes.custom([] {
            return current_screen_type == SCREEN_LOADGAME && pGUIWindow_CurrentMenu &&
                   pGUIWindow_CurrentMenu->eWindowType == WINDOW_LOAD ? menuThumbnail().size() : std::size_t(0);
        });
        test.startTaping();
        if (heldItem) {
            game.goToInventory(0);
            InventoryEntry first;
            for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
                if (entry.zone() == INVENTORY_ZONE_GRID && !first)
                    first = entry;
            ASSERT_TRUE(first);
            game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + first.geometry().topLeft() * 32 + Pointi(16, 16));
            game.tick();
            ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        saveThroughInput(game);
        const auto slotPath = profile / "saves/save000.ec6";
        const auto bytes = readSlot(slotPath);
        auto container = mm6::decodeSaveContainer(bytes);
        ASSERT_EQ(container.version, heldItem ? 7 : 5);
        const auto pixels = mm6::decodeSaveThumbnailSection(container, GameTitle::MM6);
        ASSERT_EQ(pixels.size(), mm6::SAVE_THUMBNAIL_BYTES);
        if (heldItem) {
            const std::unique_ptr<mm6::SessionSaveFields> fields(
                new mm6::SessionSaveFields(mm6::decodeSessionSave(bytes, GameTitle::MM6)));
            EXPECT_EQ(fields->thumbnailRgba, pixels);
            EXPECT_EQ(mm6::encodeSessionSave(*fields, GameTitle::MM6), bytes);
        } else {
            const std::unique_ptr<mm6::V5SaveFields> fields(
                new mm6::V5SaveFields(mm6::decodeV5Save(bytes, GameTitle::MM6)));
            EXPECT_EQ(fields->thumbnailRgba, pixels);
            EXPECT_EQ(mm6::encodeV5Save(*fields, GameTitle::MM6), bytes);
        }
        openLoadMenu(game);
        EXPECT_EQ(menuThumbnail(), pixels);
        EXPECT_CONTAINS(quadTape.back(), (DrawnQuad{"", {283, 160}}));
        loadSelectedSlot(game);

        game.goToMainMenu();
        game.pressGuiButton("MainMenu_LoadGame");
        game.tick(3);
        EXPECT_EQ(menuThumbnail(), pixels);
        EXPECT_CONTAINS(quadTape.back(), (DrawnQuad{"", {365, 220}}));
        loadSelectedSlot(game);

        mm6::removeSaveThumbnailSection(&container, GameTitle::MM6);
        writeSlot(slotPath, mm6::encodeSaveContainer(container));
        openLoadMenu(game);
        EXPECT_TRUE(menuThumbnail().empty());
        loadSelectedSlot(game);
        EXPECT_EQ(screenTape.back(), SCREEN_GAME);
        EXPECT_EQ(previewTape, tape(std::size_t(0), mm6::SAVE_THUMBNAIL_BYTES, std::size_t(0), mm6::SAVE_THUMBNAIL_BYTES, std::size_t(0)));
        if (heldItem) {
            ASSERT_EQ(heldTape.size(), 2);
            EXPECT_NE(heldTape[1], ITEM_NULL);
            EXPECT_EQ(heldTape, tape(ITEM_NULL, heldTape[1]));
        } else {
            EXPECT_EQ(heldTape, tape(ITEM_NULL));
        }
        test.stopTaping();
        game.goToMainMenu();
    }
}

GAME_TEST(MM6OffscreenFrame, DISABLED_PopulatedSaveLoadCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *destination = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(destination, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(destination));
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT({
        game.runGameRoutine([] {
            mm6::disarmFirstMapManualSave();
            mm6::testing::setNativeProfileRootForTest({});
        });
        std::filesystem::remove_all(profile);
    });
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto capture = [&](std::string_view suffix, bool world) {
        RgbaImage frame;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            if (world) {
                engine->drawWorld();
                engine->drawHUD();
            }
            GUI_UpdateWindows();
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
        const std::filesystem::path path(destination);
        const std::string output = (path.parent_path() / fmt::format("{}-{}.png", path.stem().string(), suffix)).string();
        writeOffscreenCapture(output.c_str(), frame);
    };
    const char *copiedSave = std::getenv("MM6_OFFSCREEN_COPIED_SAVE");
    if (copiedSave) {
        // Optional owner regression input must already be a disposable copy, never an owner profile.
        const std::filesystem::path input = std::filesystem::canonical(copiedSave);
        ASSERT_TRUE(std::filesystem::is_regular_file(input));
        ASSERT_EQ(input.parent_path().parent_path(), std::filesystem::canonical(std::filesystem::temp_directory_path()));
        ASSERT_TRUE(input.parent_path().filename().string().starts_with("mm6-restart-"));
        ASSERT_EQ(std::filesystem::status(input.parent_path()).permissions() &
            (std::filesystem::perms::group_all | std::filesystem::perms::others_all), std::filesystem::perms::none);
        ASSERT_LE(std::filesystem::file_size(input), 64u * 1024u * 1024u);
        const auto original = readSlot(input);
        std::filesystem::create_directory(profile / "saves");
        writeSlot(profile / "saves/save000.ec6", original);
        game.pressGuiButton("MainMenu_LoadGame");
        game.tick(3);
        ASSERT_EQ(menuSlot("save000.ec6"), 0);
        loadSelectedSlot(game);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        saveThroughInput(game, true);
        ASSERT_EQ(readSlot(input), original);
    } else {
        startNewGameThroughInput(game);
        saveThroughInput(game);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    const int row = menuSlot("save000.ec6");
    ASSERT_GE(row, 0);
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row));
    game.tick(2);
    ASSERT_FALSE(menuThumbnail().empty());
    capture("save", true);
    game.goToGame();
    openLoadMenu(game);
    ASSERT_FALSE(menuThumbnail().empty());
    capture("load", true);
    loadSelectedSlot(game);
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_FALSE(menuThumbnail().empty());
    capture("title-load", false);
}

GAME_TEST(MM6SaveThumbnails, ReplacementBacksUpTheCompletePreviousPreview) {
    // Save replacements had no thumbnail to preserve in their backups.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT({
        game.runGameRoutine([] {
            mm6::disarmFirstMapManualSave();
            mm6::testing::setNativeProfileRootForTest({});
        });
        std::filesystem::remove_all(profile);
    });
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    saveThroughInput(game);
    const auto slotPath = profile / "saves/save000.ec6";
    const auto backupPath = profile / "saves/save000.ec6.bak";
    const auto first = readSlot(slotPath);
    game.pressKey(PlatformKey::KEY_RIGHT);
    game.tick(4);
    game.releaseKey(PlatformKey::KEY_RIGHT);
    saveThroughInput(game, true);
    const auto second = readSlot(slotPath);
    EXPECT_NE(first, second);
    EXPECT_EQ(readSlot(backupPath), first);
    const auto pixels = mm6::decodeSaveThumbnailSection(mm6::decodeSaveContainer(second), GameTitle::MM6);
    ASSERT_EQ(pixels.size(), mm6::SAVE_THUMBNAIL_BYTES);
    openLoadMenu(game);
    EXPECT_EQ(menuThumbnail(), pixels);
    loadSelectedSlot(game);

    auto malformed = mm6::decodeSaveContainer(second);
    malformed.sections.back().payload.pop_back();
    writeSlot(slotPath, mm6::encodeSaveContainer(malformed));
    openLoadMenu(game);
    EXPECT_NE(menuSlot("save000.ec6"), -1); // The slot loads from its valid backup.
    EXPECT_EQ(menuThumbnail(),
              mm6::decodeSaveThumbnailSection(mm6::decodeSaveContainer(first), GameTitle::MM6));
    EXPECT_EQ(readSlot(backupPath), first);
}
