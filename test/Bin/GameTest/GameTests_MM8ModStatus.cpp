#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8PrivateModsTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Timer.h"
#include "Utility/ScopeGuard.h"

static std::vector<std::string> physicalOwners() {
    std::vector<std::string> result;
    const auto context = mm8::liveInventoryContext();
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries()) {
            const auto raw = captureMM8WorldItem(*entry, context);
            result.push_back(fmt::format("{}:{}:", roster, entry.index()) +
                std::string(reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size()));
        }
    }
    return result;
}

static void preparePortraitMode(private_mm8_test::Files &files, std::string_view mode) {
    ASSERT_TRUE(mode == "loaded" || mode == "invalid" || mode == "missing" || mode == "off");
    if (mode == "loaded" || mode == "invalid")
        files.install(*pParty);
    if (mode == "invalid") {
        // Only this scope's synthetic temporary package is changed. Invalidate before its next enabled epoch.
        files.setEnabled(false);
        (void) optionalMM8Portrait(pParty->pCharacters.rosterAt(0));
        const char *directory = std::getenv("ENROTH_MM8_MOD_DIR");
        ASSERT_NE(directory, nullptr);
        for (size_t roster = 0; roster < 5; ++roster) {
            const auto &body = pParty->pCharacters.rosterAt(roster);
            const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
            const auto path = std::filesystem::path(directory) /
                mm8::mods::privatePortraitDirectory(binding.instanceId, body.uCurrentFace) / "normal.png";
            std::ofstream(path, std::ios::binary) << "invalid synthetic PNG";
        }
        files.setEnabled(true);
    } else if (mode == "off") {
        files.setEnabled(false);
    }
    for (size_t roster = 0; roster < 5; ++roster)
        (void) optionalMM8Portrait(pParty->pCharacters.rosterAt(roster));
}

static void openPanel(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    ASSERT_TRUE(gameTimer->isPaused());
}

static std::string expectedArmor() {
    const char *mode = std::getenv("ENROTH_MM8_PRIVATE_ARMOR_EXPECT");
    if (!mode || std::string_view(mode) == "disabled")
        return "Armor AC overrides: Off";
    if (std::string_view(mode) == "loaded")
        return "Armor AC overrides: 1 loaded";
    if (std::string_view(mode) == "ignored")
        return "Armor AC overrides: Native (1 invalid)";
    throw Exception("Unknown isolated armor startup witness mode");
}

static std::string expectedRow(std::string_view name, bool enabled) {
    return fmt::format("{}: {}", name, enabled ? "On" : "Off");
}

static std::string expectedPortrait(std::string_view mode) {
    if (mode == "loaded") return "Custom portraits: 5 loaded";
    if (mode == "invalid") return "Custom portraits: Native (5 invalid)";
    if (mode == "missing") return "Custom portraits: Native (no files)";
    return "Custom portraits: Off";
}

GAME_TEST(MM8ModStatus, EffectiveOptionalPackagesRemainReadOnlyAcrossPauseBackAndNativeFallback) {
    for (std::string_view mode : {"loaded", "invalid", "missing", "off"}) {
        SCOPED_TRACE(mode);
        test.prepareForNextTest();
        private_mm8_test::Files files;
        ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
        ASSERT_NO_FATAL_FAILURE(preparePortraitMode(files, mode));
        const auto items = physicalOwners();
        const auto gold = pParty->GetGold();
        ASSERT_TRUE(pParty->hasActiveCharacter());
        const auto selected = pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())).instanceId;
        auto texts = tapes.allGUIWindowsText();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(openPanel(game));
        const auto paused = pParty->GetPlayingTime();
        game.pressAndReleaseButton(BUTTON_LEFT, {100, 282}); // A status row is not a mutation control.
        game.tick(8);
        EXPECT_CONTAINS(texts.back(), expectedPortrait(mode));
        EXPECT_CONTAINS(texts.back(), expectedArmor());
        EXPECT_EQ(pParty->GetPlayingTime(), paused);
        EXPECT_EQ(physicalOwners(), items);
        EXPECT_EQ(pParty->GetGold(), gold);
        game.pressGuiButton("SessionMods_Back");
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_MENU);
        EXPECT_TRUE(gameTimer->isPaused());
        EXPECT_EQ(pParty->GetPlayingTime(), paused);
        EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())).instanceId, selected);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_FALSE(gameTimer->isPaused());
    }
}

GAME_TEST(MM8ModStatus, ClassRecruitAndVendorRowsFollowTheEffectiveOptions) {
    // The MM8 Session mods panel left out the Dragoon class, so a save that turned the Dragoon option on looked unmodded.
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    const bool dragoonAtStartup = mm8::mods::dragoonClassEnabled(GameTitle::MM8); // Test runs come with and without the launch flag.
    MM_AT_SCOPE_EXIT(mm8::mods::setDragoonClassAdopted(false));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPanel(game));
    EXPECT_CONTAINS(texts.back(), expectedRow("Dragoon class", dragoonAtStartup));
    EXPECT_CONTAINS(texts.back(), expectedRow("Enhanced Minotaur", mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)));
    EXPECT_CONTAINS(texts.back(), std::string("Custom recruits: None")); // Valkyrie belongs to the Dragoon option.
    EXPECT_CONTAINS(texts.back(), expectedRow("Fresh vendor stock", mm8::mods::vendorRefreshEnabled(GameTitle::MM8)));
    EXPECT_CONTAINS(texts.back(), expectedRow("Horseshoe choices", mm8::mods::horseshoeSkillPointChoiceEnabled(GameTitle::MM8)));
    mm8::mods::setDragoonClassAdopted(true); // A Dragoon save that loads with the option off adopts the option.
    game.tick();
    EXPECT_CONTAINS(texts.back(), std::string("Dragoon class: On"));
    EXPECT_CONTAINS(texts.back(), std::string("Custom recruits: None"));
}

GAME_TEST(MM8ModStatus, DISABLED_Capture) {
    const char *capture = std::getenv("MM8_MOD_STATUS_CAPTURE");
    if (!capture)
        GTEST_SKIP() << "Run the separate exact hidden MM8 status capture";
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    const char *requested = std::getenv("ENROTH_MM8_MOD_STATUS_PORTRAITS");
    const std::string_view mode = requested ? requested : "loaded";
    private_mm8_test::Files files;
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    ASSERT_NO_FATAL_FAILURE(preparePortraitMode(files, mode));
    ASSERT_NO_FATAL_FAILURE(openPanel(game));
    writeOffscreenCapture(capture, drawOffscreenGameFrame(game, true)); // Preserve the options screen after actual world entry.
}
