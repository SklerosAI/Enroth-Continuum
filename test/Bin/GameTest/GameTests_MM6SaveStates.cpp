#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "Utility/ScopeGuard.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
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
    std::string created = (tempRoot / "mm6-restart-states-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveFromMenu(EngineController &game) {
    // Saves into the new slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
}

static void loadFromEscapeMenu(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

static std::string heldRecord() {
    // The item in hand with its native record, empty with free hands.
    const Item &item = pParty->pPickedItem;
    if (item.itemId == ITEM_NULL)
        return {};
    return fmt::format("{}:{:02x}", std::to_underlying(item.itemId), fmt::join(*item.mm6RawRecord, ""));
}

static int carriedItems() {
    int count = 0;
    for (const Character &character : pParty->pCharacters)
        count += character.inventory.size();
    return count;
}

GAME_TEST(MM6SaveStates, SavesAndLoadsInTurnBasedMode) {
    // The game couldn't be saved in turn-based mode, from the menu, with the quick save key or by an autosave. A load
    // from turn-based mode comes back in real time, as every load does.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto turnBasedTape = tapes.custom([] { return pParty->bTurnBasedModeOn; });
    auto timerTape = tapes.custom([] { return gameTimer->isTurnBased(); });
    auto queueTape = tapes.custom([] { return !pTurnEngine->pQueue.empty(); });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    auto screenTape = tapes.screen();
    test.startTaping();

    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    saveFromMenu(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(turnBasedTape, tape(false, true, false));
    EXPECT_EQ(timerTape, tape(false, true, false));
    EXPECT_EQ(queueTape, tape(false, true, false));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6SaveStates, SavesWithAnItemInHand) {
    // The game couldn't be saved while the party held an item on the cursor. The save keeps it, and a load puts it
    // back in hand.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto heldTape = tapes.custom(heldRecord);
    auto carriedTape = tapes.custom(carriedItems);
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.goToInventory(0);
    InventoryEntry first;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && !first)
            first = entry;
    ASSERT_TRUE(first);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + first.geometry().topLeft() * 32 + Pointi(16, 16)); // The item comes in hand.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    ASSERT_EQ(heldTape.size(), 4); // Free hands, the item, a new game, the load.
    EXPECT_EQ(heldTape, tape(std::string(), heldTape[1], std::string(), heldTape[1]));
    EXPECT_NE(heldTape[1], std::string());
    ASSERT_EQ(carriedTape.size(), 5); // With the item in a backpack, in hand, the main menu, a new game, the load.
    EXPECT_EQ(carriedTape, tape(carriedTape[0], carriedTape[0] - 1, 0, carriedTape[0], carriedTape[0] - 1));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6SaveStates, QuickLoadEndsARest) {
    // A quick load while the party waited in the rest screen was refused. It loads, and the wait is over.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto restTape = tapes.custom([] { return currentRestType; });
    auto screenTape = tapes.screen();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toCivilTime().day; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick(30); // The party waits into the next day.
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(restTape, tape(REST_NONE, REST_WAIT, REST_NONE));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(dayTape, tape(1, 2, 1));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}
