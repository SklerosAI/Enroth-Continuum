#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8HorseshoeTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Storage.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace {
struct StorageFlag {
    static constexpr std::array<const char *, 3> names = {
        "ENROTH_MM8_STORAGE", "ENROTH_MM8_CHEST_REROLL", "ENROTH_MM8_MONSTER_LOOT_REROLL"
    };
    std::array<std::optional<std::string>, names.size()> old;
    explicit StorageFlag(const char *value = "1") {
        for (size_t index = 0; index < names.size(); ++index) {
            if (const char *prior = std::getenv(names[index]))
                old[index] = prior;
            setenv(names[index], index == 0 ? value : "0", 1);
        }
    }
    ~StorageFlag() {
        for (size_t index = 0; index < names.size(); ++index) {
            if (old[index])
                setenv(names[index], old[index]->c_str(), 1);
            else
                unsetenv(names[index]);
        }
    }
};

MM8ItemRecord raw(const Item &item) {
    return captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
}

Item fixture(ItemId id = static_cast<ItemId>(655), int padding = 0xA5) {
    // Declared native item and opaque-byte fixture, not natural acquisition.
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    auto record = raw(item);
    record.setRawByte(MM8ItemByte::PADDING, padding);
    applyMM8ItemFields(record, mm8::liveItemDefinition(id), &item);
    return item;
}

std::vector<MM8ItemRecord> inventoryBytes() {
    std::vector<MM8ItemRecord> result;
    for (auto entry : pParty->activeCharacter().inventory.entries())
        result.push_back(raw(*entry));
    return result;
}

void openStorage(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    game.pressGuiButton("SessionMods_Storage");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM8_STORAGE);
}

void closeStorage(EngineController &game) {
    game.pressGuiButton("MM8Storage_Back");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

int tokenFor(std::string_view id) {
    const auto found = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, id, &GUIButton::id);
    if (found == pGUIWindow_CurrentMenu->vButtons.end())
        throw Exception("Storage test needs the ordinary visible control");
    return (*found)->msg_param;
}

void sendExpiredInput(EngineController &game, int token) {
    // Deliberate queued stale-input witness; accepted transfers below always use actual controls.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MM8StorageControl, token);
    game.tick(2);
}
} // namespace

GAME_TEST(MM8Storage, BackpackDepositWithdrawAndCancelPreserveRawItemAndPauseGameplay) {
    StorageFlag enabled;
    createClassProfileHero(game);
    auto &inventory = pParty->activeCharacter().inventory;
    inventory.clear(); // Declared isolated backpack fixture; creation equipment is not the transaction.
    const Item item = fixture();
    ASSERT_TRUE(inventory.tryAdd(item));
    const auto before = inventoryBytes();
    const auto revision = pParty->mm8StorageRevision;
    auto *random = application->component<EngineRandomComponent>();
    openStorage(game);
    const auto rng = random->captureGameplayState();
    const auto time = pParty->GetPlayingTime();
    game.tick(12);
    EXPECT_EQ(random->captureGameplayState(), rng);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    closeStorage(game);
    EXPECT_EQ(inventoryBytes(), before);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    EXPECT_TRUE(pParty->mm8Storage.empty());
    openStorage(game);
    const auto transferRng = random->captureGameplayState();
    const auto transferTime = pParty->GetPlayingTime();
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    ASSERT_EQ(pParty->mm8Storage.size(), 1);
    EXPECT_EQ(pParty->mm8Storage[0], raw(item));
    EXPECT_EQ(inventory.size(), 0);
    EXPECT_EQ(pParty->mm8StorageRevision, revision + 1);
    game.pressGuiButton("MM8Storage_WithdrawRow0");
    game.tick(2);
    EXPECT_TRUE(pParty->mm8Storage.empty());
    EXPECT_EQ(inventoryBytes(), before);
    EXPECT_EQ(pParty->mm8StorageRevision, revision + 2);
    EXPECT_EQ(random->captureGameplayState(), transferRng);
    EXPECT_EQ(pParty->GetPlayingTime(), transferTime);
    closeStorage(game);
}

GAME_TEST(MM8Storage, WithdrawnHorseshoeUsesTheSelectedRewardModeExactlyOnce) {
    // A stored horseshoe can be withdrawn and spent with either reward mode.
    StorageFlag enabled;
    createClassProfileHero(game);
    for (bool choice : {false, true}) {
        SCOPED_TRACE(choice);
        horseshoe_test::Setting setting(choice ? "1" : "0");
        auto &inventory = pParty->activeCharacter().inventory;
        inventory.clear();
        const Item shoe = fixture(horseshoe_test::item);
        ASSERT_TRUE(inventory.tryAdd(shoe));
        const auto shoeRecord = raw(shoe);
        auto stash = tapes.custom([] { return pParty->mm8Storage; });
        auto backpack = tapes.custom([] {
            const auto entry = pParty->pCharacters[0].inventory.find(horseshoe_test::item);
            return entry ? std::optional(raw(*entry)) : std::nullopt;
        });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto count = tapes.totalItemCount(horseshoe_test::item);
        auto points = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
        auto popup = tapes.custom(monsterLootPopupOpen);
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(openStorage(game));
        game.pressGuiButton("MM8Storage_DepositRow0");
        game.tick(2); // The pause menu handles the input after its first draw.
        ASSERT_EQ(stash.back(), std::vector{shoeRecord});
        game.pressGuiButton("MM8Storage_WithdrawRow0");
        game.tick(2);
        ASSERT_TRUE(stash.back().empty());
        ASSERT_EQ(backpack.back(), shoeRecord);
        ASSERT_NO_FATAL_FAILURE(closeStorage(game));
        ASSERT_NO_FATAL_FAILURE(horseshoe_test::pick(game));
        horseshoe_test::onPortrait(game, 0);
        if (choice) {
            ASSERT_TRUE(monsterLootPopupOpen());
            game.pressGuiButton("Horseshoe_Points10");
            game.tick();
        }
        ASSERT_NO_FATAL_FAILURE(horseshoe_test::closeInventory(game));
        test.stopTaping();

        EXPECT_EQ(stash, tape(std::vector<MM8ItemRecord>{}, std::vector{shoeRecord}, std::vector<MM8ItemRecord>{}));
        EXPECT_EQ(backpack, tape(std::optional(shoeRecord), std::nullopt, std::optional(shoeRecord), std::nullopt));
        EXPECT_EQ(held, tape(ITEM_NULL, horseshoe_test::item, ITEM_NULL));
        EXPECT_EQ(count, tape(1, 0, 1, 0));
        EXPECT_EQ(points.adjacentDeltas(), tape(choice ? 10 : 2));
        if (choice) {
            EXPECT_EQ(popup, tape(false, true, false));
        } else {
            EXPECT_EQ(popup, tape(false));
        }
    }
}

GAME_TEST(MM8Storage, ExpiredRowCannotWithdrawItsReplacementOrCrossWindowAndChangedRawDepositRefuses) {
    StorageFlag enabled;
    createClassProfileHero(game);
    pParty->activeCharacter().inventory.clear();
    const Item first = fixture();
    const Item second = fixture(static_cast<ItemId>(653), 0x5A);
    pParty->mm8Storage = {raw(first), raw(second)}; // Declared stash setup.
    openStorage(game);
    const int expired = tokenFor("MM8Storage_WithdrawRow0");
    game.pressGuiButton("MM8Storage_WithdrawRow0");
    game.tick(2);
    ASSERT_EQ(pParty->mm8Storage.size(), 1);
    EXPECT_EQ(pParty->mm8Storage[0], raw(second));
    const auto revision = pParty->mm8StorageRevision;
    sendExpiredInput(game, expired);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    ASSERT_EQ(pParty->mm8Storage.size(), 1);
    EXPECT_EQ(pParty->mm8Storage[0], raw(second));
    closeStorage(game);
    openStorage(game);
    sendExpiredInput(game, expired);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    // Same physical record changes after row capture. It cannot be charged/deposited as the old source.
    auto entry = pParty->activeCharacter().inventory.find(first.itemId);
    ASSERT_TRUE(entry);
    ++entry->numCharges;
    const auto changed = inventoryBytes();
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    EXPECT_EQ(inventoryBytes(), changed);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    EXPECT_EQ(pParty->mm8Storage.size(), 1);
    closeStorage(game);
}

GAME_TEST(MM8Storage, HeldDepositWithoutSelectedCharacterKeepsRecipientChangesFenced) {
    StorageFlag enabled;
    createClassProfileHero(game);
    const Item held = fixture();
    pParty->setHoldingItem(held); // Declared cursor owner, with no selected bag recipient.
    gameTimer->setPaused(true);
    pParty->setActiveCharacterIndex(-1);
    openStorage(game);
    ASSERT_FALSE(pParty->hasActiveCharacter());
    const int expired = tokenFor("MM8Storage_DepositHeld");
    game.pressGuiButton("MM8Storage_DepositHeld");
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{raw(held)});
    const auto revision = pParty->mm8StorageRevision;
    game.pressGuiButton("MM8Storage_WithdrawRow0");
    game.tick(2);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    pParty->setActiveCharacterIndex(0); // Deliberate recipient change after the no-selection snapshot.
    pParty->setHoldingItem(held);
    sendExpiredInput(game, expired);
    EXPECT_EQ(raw(pParty->pPickedItem), raw(held));
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    closeStorage(game);
}

GAME_TEST(MM8Storage, HeldAndFullBackpackRefusalsKeepBothOwnersThenDepositHeldWorks) {
    StorageFlag enabled;
    createClassProfileHero(game);
    auto &inventory = pParty->activeCharacter().inventory;
    inventory.clear();
    const Item stored = fixture(static_cast<ItemId>(653), 0x5A);
    const Item held = fixture();
    pParty->mm8Storage = {raw(stored)}; // Declared stash setup.
    openStorage(game);
    // Injecting a held source after opening witnesses withdrawal refusal, not cursor acquisition.
    pParty->setHoldingItem(held);
    const auto revision = pParty->mm8StorageRevision;
    game.pressGuiButton("MM8Storage_WithdrawRow0");
    game.tick(2);
    EXPECT_EQ(raw(pParty->pPickedItem), raw(held));
    EXPECT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{raw(stored)});
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    pParty->takeHoldingItem();
    // Fill every usable cell through the real inventory allocator as an explicit refusal fixture.
    while (inventory.tryAdd(held)) {}
    const auto full = inventoryBytes();
    ASSERT_FALSE(inventory.findSpace(stored));
    game.pressGuiButton("MM8Storage_WithdrawRow0");
    game.tick(2);
    EXPECT_EQ(inventoryBytes(), full);
    EXPECT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{raw(stored)});
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    // Reopen the UI after a declared held fixture to acquire an exact current held snapshot.
    closeStorage(game);
    inventory.clear();
    openStorage(game);
    pParty->setHoldingItem(held);
    // Native ESC is allowed to stow a held item; refresh by leaving/reentering through Session mods only.
    game.pressGuiButton("MM8Storage_Back");
    game.tick(2);
    game.pressGuiButton("SessionMods_Storage");
    game.tick(2);
    ++pParty->pPickedItem.numCharges; // Deliberate held-source change after capture must refuse the old row.
    const auto changedHeld = raw(pParty->pPickedItem);
    game.pressGuiButton("MM8Storage_DepositHeld");
    game.tick(2);
    EXPECT_EQ(raw(pParty->pPickedItem), changedHeld);
    EXPECT_EQ(pParty->mm8StorageRevision, revision);
    game.pressGuiButton("MM8Storage_Back");
    game.tick(2);
    game.pressGuiButton("SessionMods_Storage");
    game.tick(2);
    game.pressGuiButton("MM8Storage_DepositHeld");
    game.tick(2);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(pParty->mm8Storage.size(), 2);
    EXPECT_EQ(pParty->mm8Storage[1], changedHeld);
    EXPECT_EQ(pParty->mm8StorageRevision, revision + 1);
    closeStorage(game);
}

GAME_TEST(MM8Storage, StaleRecipientSessionAndRevisionRejectWithoutTransferringAnyOwner) {
    StorageFlag enabled;
    createClassProfileHero(game);
    EvtInstruction add(EVENT_Add);
    add.data.variable_descr.type = VAR_MM8_Players;
    add.data.variable_descr.value = 2;
    ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT); // Declared second retained actor fixture.
    pParty->setActiveCharacterIndex(0);
    pParty->activeCharacter().inventory.clear();
    ASSERT_TRUE(pParty->activeCharacter().inventory.tryAdd(fixture()));
    openStorage(game);
    const auto before = inventoryBytes();
    const auto revision = pParty->mm8StorageRevision;
    pParty->setActiveCharacterIndex(1); // Deliberate active-recipient race after the storage rows freeze.
    const auto other = inventoryBytes();
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    EXPECT_EQ(inventoryBytes(), other);
    EXPECT_TRUE(pParty->mm8Storage.empty());
    pParty->setActiveCharacterIndex(0);
    EXPECT_EQ(inventoryBytes(), before);
    ++pParty->mm8StorageRevision; // Explicit concurrent stash revision fixture.
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    EXPECT_TRUE(pParty->mm8Storage.empty());
    EXPECT_EQ(inventoryBytes(), before);
    EXPECT_EQ(pParty->mm8StorageRevision, revision + 1);
    closeStorage(game);
    openStorage(game);
    const std::array<size_t, 1> protagonist = {0};
    pParty->pCharacters.setActiveRosterIds(protagonist); // Restore the one-protagonist reset-domain fixture.
    beginMM8NewSessionBacking(*pParty); // Explicit session replacement race; no ordinary session reset is claimed.
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    EXPECT_TRUE(pParty->mm8Storage.empty());
    EXPECT_EQ(inventoryBytes(), before);
    closeStorage(game);
}

GAME_TEST(MM8Storage, PaginationKeepsBothListsReachableAndRefreshesAfterRemovingLastPage) {
    StorageFlag enabled;
    createClassProfileHero(game);
    pParty->activeCharacter().inventory.clear();
    for (int i = 0; i < 9; ++i) {
        ASSERT_TRUE(pParty->activeCharacter().inventory.tryAdd(fixture(static_cast<ItemId>(655), i)));
        pParty->mm8Storage.push_back(raw(fixture(static_cast<ItemId>(653), 20 + i)));
    }
    openStorage(game);
    game.pressGuiButton("MM8Storage_InventoryNext");
    game.tick(2);
    const auto expected = raw(fixture(static_cast<ItemId>(655), 8));
    game.pressGuiButton("MM8Storage_DepositRow0");
    game.tick(2);
    ASSERT_EQ(pParty->mm8Storage.size(), 10);
    EXPECT_EQ(pParty->mm8Storage.back(), expected);
    // Removing the only second-page backpack row clamps back to its populated first page.
    EXPECT_EQ(std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "MM8Storage_InventoryPrevious", &GUIButton::id),
              pGUIWindow_CurrentMenu->vButtons.end());
    game.pressGuiButton("MM8Storage_StashNext");
    game.tick(2);
    game.pressGuiButton("MM8Storage_WithdrawRow1");
    game.tick(2);
    ASSERT_EQ(pParty->mm8Storage.size(), 9);
    EXPECT_EQ(raw(*pParty->activeCharacter().inventory.find(static_cast<ItemId>(655))), raw(fixture(static_cast<ItemId>(655), 0)));
    const auto bag = inventoryBytes();
    EXPECT_EQ(std::ranges::count(bag, expected), 1);
    game.pressGuiButton("MM8Storage_StashPrevious");
    game.tick(2);
    closeStorage(game);
}

GAME_TEST(MM8Storage, DisabledStorageHasNoEntryAndLeavesNativeInventoryUntouched) {
    StorageFlag disabled("0");
    createClassProfileHero(game);
    const auto before = inventoryBytes();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    EXPECT_EQ(std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "SessionMods_Storage", &GUIButton::id), pGUIWindow_CurrentMenu->vButtons.end());
    EXPECT_EQ(inventoryBytes(), before);
    EXPECT_TRUE(pParty->mm8Storage.empty());
}

GAME_TEST(MM8Storage, DISABLED_StorageScreenCapture) {
    StorageFlag enabled;
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_STORAGE_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createClassProfileHero(game);
    pParty->activeCharacter().inventory.clear();
    for (int i = 0; i < 10; ++i) {
        ASSERT_TRUE(pParty->activeCharacter().inventory.tryAdd(fixture(static_cast<ItemId>(655), i)));
        pParty->mm8Storage.push_back(raw(fixture(static_cast<ItemId>(653), i))); // Explicit two-list display setup.
    }
    openStorage(game);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    closeStorage(game);
}
