#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformWindow.h"

namespace inventory_owner_test {
ItemId ringId() {
    const auto &context = mm8::liveInventoryContext();
    for (ItemId id : pItemTable->items.indices())
        if (context.definition(id).fields.type == ITEM_TYPE_RING && context.definition(id).footprint == Sizei(1, 1))
            return id;
    throw Exception("Native extra-item proof requires an original one-cell ring");
}

MM8ItemRecord raw(const Item &item) { return captureMM8WorldItem(item, mm8::liveInventoryContext()); }

Item fixture(ItemId id, size_t roster, int extra) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(id));
    record.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
    record.setRawByte(MM8ItemByte::OWNER, roster);
    record.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
    record.setRawByte(MM8ItemByte::PADDING, 0xA0 + extra);
    Item result;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &result);
    return result;
}

void seed() {
    // All item bodies and occupied membership are explicit owner fixtures, not earned loot or recruitment.
    const ItemId id = ringId();
    for (size_t row = 0; row < 50; ++row) {
        auto &inventory = pParty->pCharacters.rosterAt(row).inventory;
        inventory.clear();
        ASSERT_EQ(inventory.capacity(), 138);
        for (int extra = 0; extra < 12; ++extra)
            ASSERT_TRUE(inventory.tryRestoreAt(126 + extra, Pointi(extra, 0), fixture(id, row, extra), {id, Sizei(1, 1)}));
    }
    pack_test::setOrder(std::array<size_t, 5>{0, 7, 11, 28, 49}, 0);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = body.GetMaxHealth();
        body.timeToRecovery = 0_ticks;
    }
}

void expect(const Party &party, bool transferred) {
    for (size_t row = 0; row < 50; ++row) {
        SCOPED_TRACE(row);
        const auto &inventory = party.pCharacters.rosterAt(row).inventory;
        EXPECT_EQ(inventory.capacity(), 138);
        EXPECT_EQ(inventory.allocationCapacity(), 126);
        EXPECT_EQ(inventory.size(), 12 + (transferred && row == 7) - (transferred && row == 0));
        for (int extra = 0; extra < 12; ++extra) {
            SCOPED_TRACE(extra);
            const auto entry = inventory.entry(126 + extra);
            if (transferred && row == 0 && extra == 11) {
                EXPECT_FALSE(entry);
                const auto vacant = inventory.vacantItem(137);
                ASSERT_TRUE(vacant.mm8RawRecord);
                EXPECT_EQ(vacant.mm8RawRecord->rawDword(MM8ItemDword::NUMBER), 0u);
                EXPECT_EQ(vacant.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 23);
                EXPECT_EQ(vacant.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xAB);
                continue;
            }
            ASSERT_TRUE(entry);
            EXPECT_EQ(entry.geometry(), Recti(extra, 0, 1, 1));
            EXPECT_EQ(raw(*entry), raw(fixture(ringId(), row, extra)));
        }
        if (transferred && row == 7) {
            ASSERT_TRUE(inventory.entry(0));
            EXPECT_EQ(raw(*inventory.entry(0)), raw(fixture(ringId(), 0, 11)));
        }
    }
}

void expectSaved(std::string_view name, bool transferred) {
    auto selected = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
                                       engine->_mm8SessionResources->view());
    ASSERT_TRUE(selected);
    ASSERT_FALSE(selected->fromBackup);
    expect(selected->session->party(), transferred);
}

void create(EngineController &game) {
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(seed());
}
} // namespace inventory_owner_test

GAME_TEST(MM8InventoryOwnership, EveryNativeFootprintAndPhysicalRecordPreservesItsGraphAndVacantBacking) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const auto &context = mm8::liveInventoryContext();
    const MM8CharacterRecord empty;
    int checked = 0;
    std::array<bool, std::to_underlying(ITEM_TYPE_LAST) + 1> types{};
    std::map<std::pair<int, int>, ItemId> footprints;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &definition = context.definition(id);
        const auto size = definition.footprint;
        ASSERT_GT(size.w, 0);
        ASSERT_GT(size.h, 0);
        ASSERT_LE(size.w, 14);
        ASSERT_LE(size.h, 9);
        types[std::to_underlying(definition.fields.type)] = true;
        footprints.try_emplace(std::pair{size.w, size.h}, id);
        const Item item = inventory_owner_test::fixture(id, 0, 0);
        for (int index : {(std::to_underlying(id) - 1) % 138}) {
            SCOPED_TRACE(std::to_underlying(id));
            SCOPED_TRACE(index);
            CharacterInventory inventory;
            applyMM8Inventory(empty, context, &inventory);
            const Pointi position(14 - size.w, 9 - size.h);
            ASSERT_TRUE(inventory.tryRestoreAt(index, position, item, {id, size}));
            MM8CharacterRecord saved;
            captureMM8Inventory(inventory, empty, context, &saved);
            CharacterInventory restored;
            applyMM8Inventory(saved, context, &restored);
            ASSERT_TRUE(restored.entry(index));
            EXPECT_EQ(restored.entry(index).geometry(), Recti(position, size));
            EXPECT_EQ(inventory_owner_test::raw(*restored.entry(index)), inventory_owner_test::raw(item));
            for (int y = 0; y < size.h; ++y)
                for (int x = 0; x < size.w; ++x)
                    EXPECT_EQ(restored.entry(position + Pointi(x, y)).index(), index);
            Item taken = restored.take(restored.entry(index));
            EXPECT_EQ(inventory_owner_test::raw(taken), inventory_owner_test::raw(item));
            EXPECT_EQ(restored.size(), 0);
            captureMM8Inventory(restored, saved, context, &saved);
            EXPECT_EQ(saved.rawItem(index).rawDword(MM8ItemDword::NUMBER), 0u);
            EXPECT_EQ(saved.rawItem(index).rawByte(MM8ItemByte::MAX_CHARGES), 23);
            EXPECT_EQ(saved.rawItem(index).rawByte(MM8ItemByte::PADDING), 0xA0);
        }
        ++checked;
    }
    for (const auto &[dimensions, id] : footprints) {
        const Sizei size(dimensions.first, dimensions.second);
        const Item item = inventory_owner_test::fixture(id, 0, 0);
        for (int index = 0; index < 138; ++index) {
            SCOPED_TRACE(index);
            CharacterInventory inventory;
            applyMM8Inventory(empty, context, &inventory);
            ASSERT_TRUE(inventory.tryRestoreAt(index, Pointi(), item, {id, size}));
            MM8CharacterRecord saved;
            captureMM8Inventory(inventory, empty, context, &saved);
            CharacterInventory restored;
            applyMM8Inventory(saved, context, &restored);
            ASSERT_TRUE(restored.entry(index));
            EXPECT_EQ(restored.entry(index).geometry(), Recti(Pointi(), size));
            EXPECT_EQ(inventory_owner_test::raw(*restored.entry(index)), inventory_owner_test::raw(item));
            EXPECT_FALSE(restored.tryRestoreAt(index, Pointi(13, 8), item, {id, size}));
        }
    }
    EXPECT_EQ(checked, 802); // Selected original item table, not an assertion against copied private names/content.
    for (ItemType type : {ITEM_TYPE_SINGLE_HANDED, ITEM_TYPE_ARMOUR, ITEM_TYPE_RING, ITEM_TYPE_WAND, ITEM_TYPE_POTION, ITEM_TYPE_GOLD})
        EXPECT_TRUE(types[std::to_underlying(type)]);
    testing::Test::RecordProperty("native_definitions", checked);
    testing::Test::RecordProperty("distinct_footprints", footprints.size());
    EXPECT_EQ(pParty->pCharacters.gameTitle(), GameTitle::MM8);
}

GAME_TEST(MM8InventoryOwnership, ByIdInsertionUsesOnlyOrdinaryVacanciesWithRetainedExtraOwners) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &inventory = pParty->pCharacters.rosterAt(0).inventory;
    inventory.clear();
    const ItemId id = inventory_owner_test::ringId();
    const auto item = inventory_owner_test::fixture(id, 0, 0);
    for (int index = 0; index < 110; ++index)
        ASSERT_TRUE(inventory.tryRestoreAt(index, Pointi(index % 14, index / 14), item, {id, Sizei(1, 1)}));
    for (int index = 110; index < 126; ++index)
        ASSERT_TRUE(inventory.tryRestoreAt(index, static_cast<ItemSlot>(index - 109), item, {id, Sizei(1, 1)}));
    ASSERT_TRUE(inventory.tryRestoreAt(137, Pointi(13, 8), item, {id, Sizei(1, 1)}));
    ASSERT_EQ(inventory.size(), 127);
    EXPECT_FALSE(mm8::addItemById(&inventory, id));
    Item extra = inventory.take(inventory.entry(137));
    EXPECT_FALSE(mm8::addItemById(&inventory, id));
    Item ordinary = inventory.take(inventory.entry(109));
    const auto added = mm8::addItemById(&inventory, id);
    ASSERT_TRUE(added);
    EXPECT_EQ(added.index(), 109);
    EXPECT_EQ(inventory_owner_test::raw(*added).rawByte(MM8ItemByte::MAX_CHARGES), 23);
    EXPECT_EQ(inventory_owner_test::raw(*added).rawByte(MM8ItemByte::PADDING), 0xA0);
    EXPECT_EQ(inventory.size(), 126);
    EXPECT_FALSE(inventory.entry(126));
    EXPECT_FALSE(inventory.entry(137));
    (void) extra;
    (void) ordinary;
}

GAME_TEST(MM8InventoryOwnershipProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::create(game));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, false));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expectSaved("save000.mm8", false));
}

GAME_TEST(MM8InventoryOwnershipProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, false));
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(11 * 32 + 16, 16));
    game.tick();
    const auto transferred = inventory_owner_test::raw(inventory_owner_test::fixture(inventory_owner_test::ringId(), 0, 11));
    EXPECT_EQ(inventory_owner_test::raw(pParty->pPickedItem), transferred);
    game.pressAndReleaseButton(BUTTON_LEFT, mm8HudPortraitPosition(1) + Pointi(31, 40));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, true));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expectSaved("quicksave0.mm8", true));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expectSaved("save000.mm8", false));
}

GAME_TEST(MM8InventoryOwnershipProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, true));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, false));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8InventoryOwnership, DISABLED_CaptureExtraRecordInventory) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::create(game));
    game.goToInventory(0);
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, false));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8InventoryOwnershipProfile, DISABLED_CaptureRetainedProfile) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    ASSERT_NO_FATAL_FAILURE(inventory_owner_test::expect(*pParty, true));
    game.goToInventory(1);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
