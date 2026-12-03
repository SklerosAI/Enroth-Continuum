#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

/** Temple chest 4 as native bytes: its type, flags, all 140 item records and all 140 matrix words. */
struct ChestReceipt {
    int type = 0;
    int flags = 0;
    std::array<std::string, 140> items;
    std::array<int16_t, 140> grid = {};
    bool operator==(const ChestReceipt &) const = default;
};

static ChestReceipt receiptOf(const Chest_MM7 &wire) {
    ChestReceipt result;
    result.type = wire.chestTypeId;
    result.flags = wire.flags;
    for (int index = 0; index < 140; ++index)
        result.items[index] = std::string(reinterpret_cast<const char *>(&wire.items[index]), sizeof(Item_MM7));
    result.grid = wire.inventoryMatrix;
    return result;
}

static const MM8InventoryContext &inventoryContext() {
    return engine->_mm8SessionResources->view().inventory;
}

static Chest_MM7 liveTempleChest() {
    Chest_MM7 result;
    captureMM8Chest(vChests[kTempleChest], inventoryContext(), &result);
    return result;
}

static std::unique_ptr<MM8StagedSession> savedSession(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Chest proof requires its valid primary slot, not backup fallback");
    return std::move(candidate->session);
}

static Chest_MM7 savedTempleChest(const MM8StagedSession &session) {
    if (!session.indoorDelta() || pMapTable->GetMapInfo(session.header().mapName()) != pMapTable->GetMapInfo("d05.blv"))
        throw Exception("Chest proof requires a save made in the Abandoned Temple");
    return session.indoorDelta()->chests.at(kTempleChest);
}

static int gridCells(const Chest_MM7 &wire) {
    const Sizei size = mm8::nativeChestSizes().at(wire.chestTypeId);
    return size.w * size.h;
}

static int firstPackableIndex(const Chest_MM7 &wire) {
    // The record anchored first in row-major cell order that isn't gold, so a click lifts it onto the cursor.
    for (int cell = 0; cell < gridCells(wire); ++cell) {
        const int value = wire.inventoryMatrix[cell];
        if (value <= 0)
            continue;
        int32_t number = 0;
        std::memcpy(&number, &wire.items[value - 1], sizeof(number));
        if (pItemTable->items[static_cast<ItemId>(number)].type != ITEM_TYPE_GOLD)
            return value - 1;
    }
    throw Exception("Temple chest {} shows nothing but gold on its grid", kTempleChest);
}

static Pointi anchorCell(const Chest_MM7 &wire, int index) {
    const int width = mm8::nativeChestSizes().at(wire.chestTypeId).w;
    for (int cell = 0; cell < gridCells(wire); ++cell)
        if (wire.inventoryMatrix[cell] == index + 1)
            return Pointi(cell % width, cell / width);
    throw Exception("Temple chest record {} has no grid anchor", index);
}

static ChestReceipt withoutItem(const Chest_MM7 &wire, int index) {
    // Native 0x420842 zeroes the item's footprint cells and resets its record with 0x403186, which keeps the
    // maximum-charges byte at 0x19 and the padding byte at 0x1B.
    ChestReceipt result = receiptOf(wire);
    const Pointi anchor = anchorCell(wire, index);
    const int anchorWord = -(anchor.y * mm8::nativeChestSizes().at(wire.chestTypeId).w + anchor.x + 1);
    for (int cell = 0; cell < gridCells(wire); ++cell)
        if (result.grid[cell] == index + 1 || result.grid[cell] == anchorWord)
            result.grid[cell] = 0;
    std::string &record = result.items[index];
    for (size_t byte = 0; byte < record.size(); ++byte)
        if (byte != 0x19 && byte != 0x1B)
            record[byte] = 0;
    return result;
}

static std::string itemSignature(const Item &item) {
    return fmt::format("{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}", std::to_underlying(item.itemId), std::to_underlying(item.flags),
        item.potionPower, item.goldAmount, item.standardEnchantment ? std::to_underlying(*item.standardEnchantment) : -1,
        item.standardEnchantmentStrength, std::to_underlying(item.specialEnchantment), item.numCharges, item.maxCharges,
        item.lichJarCharacterIndex, item.enchantmentExpirationTime.ticks());
}

static std::string recordSignature(const Chest_MM7 &wire, int index) {
    Item item;
    applyMM8WorldItem(std::bit_cast<MM8ItemRecord>(wire.items[index]), inventoryContext(), &item);
    return itemSignature(item);
}

static std::map<int, std::string> chestSignatures(const Chest &chest) {
    // Every item by its physical record, with its grid cell, or -1 while it waits unplaced.
    std::map<int, std::string> result;
    for (auto entry : chest.inventory.entries()) {
        const bool placed = entry.zone() == INVENTORY_ZONE_GRID;
        result[entry.index()] = fmt::format("{}:{}:{}", placed ? entry.geometry().x : -1, placed ? entry.geometry().y : -1,
            itemSignature(*entry));
    }
    return result;
}

static std::map<int, std::string> chestSignatures(const Chest_MM7 &wire) {
    Chest chest;
    applyMM8Chest(wire, mm8::nativeChestSizes().at(wire.chestTypeId), inventoryContext(), &chest);
    return chestSignatures(chest);
}

static std::map<int, std::string> withoutSignature(std::map<int, std::string> signatures, int index) {
    signatures.erase(index);
    return signatures;
}

static std::vector<std::string> packSignatures(const Party &party) {
    // Every item the hero carries, equipped or packed, in a stable order.
    std::vector<std::string> result;
    for (auto entry : party.pCharacters[0].inventory.entries())
        result.push_back(itemSignature(*entry));
    std::ranges::sort(result);
    return result;
}

static std::vector<std::string> withTaken(std::vector<std::string> pack, const Chest_MM7 &wire, int index) {
    pack.push_back(recordSignature(wire, index));
    std::ranges::sort(pack);
    return pack;
}

static void takeIntoPack(EngineController &game, const Chest_MM7 &wire, int index) {
    // Lifts the item with a click, drops it on the hero's portrait key and closes the chest.
    clickChestCell(game, kTempleChest, anchorCell(wire, index));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ChestProfile, DISABLED_WriteProfile) {
    // A sprung trap and an item taken from the temple chest must reach an ordinary Save menu save as the chest's
    // untrapped flags, every native item record and grid word, and the exact item in the hero's pack.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE)); // Below twice the lock.
    EXPECT_EQ(liveTempleChest().flags, std::to_underlying(CHEST_TRAPPED)); // Shipped trapped and not yet laid out.
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto hpTape = charTapes.hp(0);
    auto trapTape = tapes.custom([] { return trapSprites(); });
    test.startTaping();
    game.tick();

    pressSpace(game); // The trap goes off.
    const Chest_MM7 sprung = liveTempleChest();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    waitForTrapEffect(game);
    standAtEventFace(game, 85);
    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);

    EXPECT_EQ(windowTape, tape(-1, kTempleChest));
    EXPECT_LT(hpTape.min(), hpTape.front());
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_EQ(sprung.flags, std::to_underlying(CHEST_ITEMS_PLACED)); // Native 0x41FEF0 sets 0x2, the spring clears 0x1.
    EXPECT_EQ(receiptOf(liveTempleChest()), receiptOf(sprung));
    const int taken = firstPackableIndex(sprung);
    const ChestReceipt expectedChest = withoutItem(sprung, taken);
    const auto expectedItems = withoutSignature(chestSignatures(sprung), taken);
    const std::vector<std::string> expectedPack = withTaken(packSignatures(*pParty), sprung, taken);
    takeIntoPack(game, sprung, taken);

    EXPECT_EQ(receiptOf(liveTempleChest()), expectedChest);
    EXPECT_EQ(chestSignatures(vChests[kTempleChest]), expectedItems);
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    saveClassProfile(game, true);
    const auto saved = savedSession("save000.mm8");
    const Chest_MM7 savedChest = savedTempleChest(*saved);
    EXPECT_EQ(receiptOf(savedChest), expectedChest);
    EXPECT_EQ(chestSignatures(savedChest), expectedItems);
    EXPECT_EQ(packSignatures(saved->party()), expectedPack);
    EXPECT_EQ(receiptOf(liveTempleChest()), expectedChest);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8ChestProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the chest and pack of the ordinary save, the chest opens with no trap, and a second item
    // taken from it quicksaves on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto session = savedSession("save000.mm8");
    const Chest_MM7 savedChest = savedTempleChest(*session);
    const std::vector<std::string> savedPack = packSignatures(session->party());
    EXPECT_EQ(savedChest.flags, std::to_underlying(CHEST_ITEMS_PLACED));
    const int taken = firstPackableIndex(savedChest);
    const ChestReceipt expectedChest = withoutItem(savedChest, taken);
    const auto expectedItems = withoutSignature(chestSignatures(savedChest), taken);
    const std::vector<std::string> expectedPack = withTaken(savedPack, savedChest, taken);
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_EQ(receiptOf(liveTempleChest()), receiptOf(savedChest));
    EXPECT_EQ(chestSignatures(vChests[kTempleChest]), chestSignatures(savedChest));
    EXPECT_EQ(packSignatures(*pParty), savedPack);

    standAtEventFace(game, 85);
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto hpTape = charTapes.hp(0);
    auto trapTape = tapes.custom([] { return trapSprites(); });
    test.startTaping();
    game.tick();
    pressSpace(game);

    EXPECT_EQ(windowTape, tape(-1, kTempleChest));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(trapTape, tape(0));
    EXPECT_EQ(receiptOf(liveTempleChest()), receiptOf(savedChest)); // Opening a laid-out chest rolls nothing.
    takeIntoPack(game, savedChest, taken);
    EXPECT_EQ(receiptOf(liveTempleChest()), expectedChest);
    EXPECT_EQ(chestSignatures(vChests[kTempleChest]), expectedItems);
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    quicksave(game);
    const auto quick = savedSession("quicksave0.mm8");
    const Chest_MM7 quickChest = savedTempleChest(*quick);
    EXPECT_EQ(receiptOf(quickChest), expectedChest);
    EXPECT_EQ(chestSignatures(quickChest), expectedItems);
    EXPECT_EQ(packSignatures(quick->party()), expectedPack);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8ChestProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process reloads both takings from the quicksave and rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto first = savedSession("save000.mm8");
    const Chest_MM7 firstChest = savedTempleChest(*first);
    const int taken = firstPackableIndex(firstChest);
    const ChestReceipt expectedChest = withoutItem(firstChest, taken);
    const auto expectedItems = withoutSignature(chestSignatures(firstChest), taken);
    const std::vector<std::string> expectedPack = withTaken(packSignatures(first->party()), firstChest, taken);
    const auto retained = savedSession("quicksave0.mm8");
    const Chest_MM7 retainedChest = savedTempleChest(*retained);
    EXPECT_EQ(receiptOf(retainedChest), expectedChest);
    EXPECT_EQ(chestSignatures(retainedChest), expectedItems);
    EXPECT_EQ(packSignatures(retained->party()), expectedPack);
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_EQ(receiptOf(liveTempleChest()), expectedChest);
    EXPECT_EQ(chestSignatures(vChests[kTempleChest]), expectedItems);
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
