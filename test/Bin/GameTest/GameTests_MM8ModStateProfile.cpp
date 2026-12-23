#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8StorageProfileTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/UI/UISaveLoad.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

enum class ModStateDamage {
    StashItem,
    FortuneReceipt,
};

static bool modStateRunsAsRoot() {
#ifdef _WIN32
    return false;
#else
    return geteuid() == 0;
#endif
}

static std::vector<std::string> modStateSaveNames() {
    std::vector<std::string> result;
    for (const auto &entry : std::filesystem::directory_iterator(*mm8::startupSessionProfile() / "saves"))
        result.push_back(entry.path().filename().string());
    std::ranges::sort(result);
    return result;
}

static std::string modStateSaveBytes(std::string_view name) {
    return std::string(ufs->read(fmt::format("saves/{}", name)).str());
}

static std::vector<MM8ItemRecord> modStateSavedStash(const std::string &bytes) {
    const MM8StagedSession session(Blob::view(bytes), engine->_mm8SessionResources->view());
    return session.party().mm8Storage;
}

static void depositOpaqueItem(EngineController &game) {
    game.runGameRoutine([] {
        Item opaque;
        applyMM8ItemFields(storage_profile::opaqueItem(), mm8::liveItemDefinition(static_cast<ItemId>(54)), &opaque);
        pParty->setHoldingItem(opaque);
    });
    ASSERT_NO_FATAL_FAILURE(storage_profile::depositHeld(game));
    ASSERT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{storage_profile::opaqueItem()});
}

static std::string damagedQuickSave(const std::string &original, ModStateDamage damage) {
    MM8SaveEnvelope envelope;
    deserialize(Blob::view(original), &envelope);
    std::string fork(envelope.read(MM8_FORK_STATE_ENTRY).str());
    if (damage == ModStateDamage::StashItem) {
        const size_t offset = fork.size() - MM8ItemRecord::byteSize; // The stash is the fork's last block.
        MM8ItemRecord item;
        deserialize(Blob::view(std::string_view(fork).substr(offset)), &item);
        item.setRawDword(MM8ItemDword::NUMBER, 0);
        Blob raw;
        serialize(item, &raw);
        fork.replace(offset, MM8ItemRecord::byteSize, raw.str());
    } else {
        const size_t magic = fork.find("EC8T");
        if (magic == std::string::npos || fork.rfind("EC8T") != magic)
            throw Exception("Expected one Fortune receipt block in the fork");
        fork[magic + 3] = 'X';
    }
    envelope.upsert(MM8_FORK_STATE_ENTRY, Blob::fromString(std::move(fork)), MM8SaveOutputPolicy::PORT_SESSION);
    Blob result;
    serialize(envelope, &result);
    return std::string(result.str());
}

GAME_TEST(MM8ModStateProfile, DISABLED_DamagedStashOrReceiptRefusesQuickLoad) {
    // A quick save with a damaged stash item or Fortune receipt refuses to load. The game, the stash and the file stay as they were.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(depositOpaqueItem(game));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string quickName = getCurrentQuickSave();
    ASSERT_TRUE(ufs->exists(fmt::format("saves/{}", quickName)));
    const std::string original = modStateSaveBytes(quickName);
    ASSERT_EQ(modStateSavedStash(original), std::vector<MM8ItemRecord>{storage_profile::opaqueItem()});
    ASSERT_NO_FATAL_FAILURE(storage_profile::withdraw(game, 0));
    const std::string stashDamaged = damagedQuickSave(original, ModStateDamage::StashItem);
    const std::string receiptDamaged = damagedQuickSave(original, ModStateDamage::FortuneReceipt);

    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto stashTape = tapes.custom([] { return pParty->mm8Storage; });
    auto itemsTape = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto namesTape = tapes.custom([] { return modStateSaveNames(); });
    auto quickTape = tapes.custom([quickName] { return modStateSaveBytes(quickName); });
    test.startTaping();
    for (const std::string *damaged : {&stashDamaged, &receiptDamaged}) {
        ufs->write(fmt::format("saves/{}", quickName), Blob::fromString(*damaged));
        game.pressAndReleaseKey(PlatformKey::KEY_F9);
        game.tick();
    }
    test.stopTaping();
    EXPECT_EQ(screenTape, tape(SCREEN_GAME));
    EXPECT_CONTAINS(statusTape, std::string("MM8 save could not be loaded."));
    EXPECT_EQ(stashTape, tape(std::vector<MM8ItemRecord>{}));
    EXPECT_EQ(itemsTape.size(), 1u);
    EXPECT_EQ(namesTape.size(), 1u);
    EXPECT_TRUE(std::ranges::contains(namesTape.front(), quickName));
    EXPECT_EQ(quickTape, tape(stashDamaged, receiptDamaged)); // Neither refusal repairs or removes the file.

    ufs->write(fmt::format("saves/{}", quickName), Blob::fromString(original));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishClassProfileLoad(game);
    EXPECT_EQ(pParty->mm8Storage, std::vector<MM8ItemRecord>{storage_profile::opaqueItem()});
}

GAME_TEST(MM8ModStateProfile, DISABLED_FailedSaveKeepsTheOldSaveAndTheStash) {
    // A Save menu write that fails keeps the old save and the stash. The next save writes the stash and backs up the old save.
    if (modStateRunsAsRoot())
        GTEST_SKIP() << "Root writes folders whatever their permissions.";
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8));
    createClassProfileHero(game);
    saveClassProfile(game, true);
    ASSERT_NO_FATAL_FAILURE(depositOpaqueItem(game));
    const auto saves = *mm8::startupSessionProfile() / "saves";
    const auto originalMode = std::filesystem::status(saves).permissions();
    ScopeGuard restoreMode([&] {
        std::error_code ignored;
        std::filesystem::permissions(saves, originalMode, ignored);
    });

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (saveLoadMenu()->selectedSlot().fileName != "save000.mm8") {
        const auto &slots = saveLoadMenu()->slots();
        const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
        ASSERT_NE(found, slots.end());
        game.pressGuiButton(fmt::format("SaveMenu_Slot{}", found - slots.begin()));
        game.tick(2);
    }
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");

    auto screenTape = tapes.screen();
    auto renderedText = tapes.allGUIWindowsText();
    auto slotTape = tapes.custom([] { return current_screen_type == SCREEN_SAVEGAME ? saveLoadMenu()->selectedSlot().fileName : std::string(); });
    auto stashTape = tapes.custom([] { return pParty->mm8Storage; });
    auto namesTape = tapes.custom(modStateSaveNames);
    auto primaryTape = tapes.custom([] { return modStateSaveBytes("save000.mm8"); });
    auto backupTape = tapes.custom([] {
        return ufs->exists("saves/save000.mm8.bak") ? modStateSaveBytes("save000.mm8.bak") : std::string();
    });
    test.startTaping();
    game.tick();

    const auto writeBits = std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write;
    std::filesystem::permissions(saves, originalMode & ~writeBits);
    ASSERT_TRUE(mm8::startupSessionProfile());
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The pressed Save button animates before it saves.
    ASSERT_EQ(screenTape, tape(SCREEN_SAVEGAME));
    EXPECT_EQ(slotTape, tape(std::string("save000.mm8")));
    EXPECT_CONTAINS(renderedText.flatten(), std::string("MM8 save could not be confirmed."));
    ASSERT_EQ(primaryTape.size(), 1u);
    EXPECT_EQ(backupTape, tape(std::string()));

    std::filesystem::permissions(saves, originalMode);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    EXPECT_EQ(screenTape, tape(SCREEN_SAVEGAME, SCREEN_GAME));
    EXPECT_EQ(slotTape, tape(std::string("save000.mm8"), std::string()));
    EXPECT_EQ(stashTape, tape(std::vector<MM8ItemRecord>{storage_profile::opaqueItem()}));
    EXPECT_EQ(namesTape, tape(std::vector<std::string>{"autosave.mm8", "save000.mm8"}, std::vector<std::string>{"autosave.mm8", "save000.mm8", "save000.mm8.bak"}));
    ASSERT_EQ(primaryTape.size(), 2u);
    EXPECT_EQ(modStateSavedStash(primaryTape.front()), std::vector<MM8ItemRecord>{});
    EXPECT_EQ(modStateSavedStash(primaryTape.back()), std::vector<MM8ItemRecord>{storage_profile::opaqueItem()});
    EXPECT_EQ(backupTape, tape(std::string(), primaryTape.front()));
}
