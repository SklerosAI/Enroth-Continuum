#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/MM8/MM8CharacterClass.h"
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
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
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

namespace forced_initial_profile {

constexpr std::array<int, 4> kRosters = {8, 16, 24, 32};

struct InventoryReceipt {
    std::array<std::string, MM8CharacterRecord::nativeItemCount> items;
    std::array<int32_t, MM8CharacterRecord::inventoryCellCount> grid;
    std::array<int32_t, MM8CharacterRecord::equipmentLinkCount> equipment;
    bool operator==(const InventoryReceipt &) const = default;
};

using Receipts = std::array<InventoryReceipt, kRosters.size()>;

static InventoryReceipt receiptOf(const MM8CharacterRecord &record) {
    InventoryReceipt result;
    for (int index = 0; index < MM8CharacterRecord::nativeItemCount; ++index) {
        const auto item = record.rawItem(index);
        result.items[index] = std::string(reinterpret_cast<const char *>(item.bytes().data()), item.bytes().size());
    }
    for (int cell = 0; cell < MM8CharacterRecord::inventoryCellCount; ++cell)
        result.grid[cell] = record.rawInventoryCell(cell);
    for (int slot = 0; slot < MM8CharacterRecord::equipmentLinkCount; ++slot)
        result.equipment[slot] = record.rawEquipmentLink(slot);
    return result;
}

static Receipts rawReceipts(const MM8SaveEnvelope &packet) {
    const MM8PartyRecord raw(packet.read("party.bin"));
    Receipts result;
    for (size_t index = 0; index < kRosters.size(); ++index)
        result[index] = receiptOf(raw.character(kRosters[index]));
    return result;
}

static Receipts liveReceipts() {
    const auto packet = retainMM8SessionPacket(*pParty);
    const MM8PartyRecord original = packet ? MM8PartyRecord(packet->read("party.bin")) : retainMM8NewSessionBacking(*pParty);
    Receipts result;
    for (size_t index = 0; index < kRosters.size(); ++index) {
        auto character = original.character(kRosters[index]);
        captureMM8Inventory(pParty->pCharacters.rosterAt(kRosters[index]).inventory, character, inventoryContext(), &character);
        result[index] = receiptOf(character);
    }
    return result;
}

// Original ring/amulet enchantment domains.
static bool nativeDragonGearEnchantmentAllowed(int tier, uint32_t standard, uint32_t strength, uint32_t special) {
    std::array<uint32_t, 2> range;
    if (tier == 2) {
        range = {1, 5};
    } else if (tier == 3) {
        range = {3, 8};
    } else if (tier == 5) {
        range = {10, 17};
    } else {
        return false;
    }
    if (standard != 0) {
        const bool allowed = (standard >= 1 && standard <= 17) || (standard >= 19 && standard <= 21);
        return allowed && special == 0 && strength >= range[0] && strength <= range[1];
    }
    if (strength != 0 || special == 0 || tier == 2)
        return false;
    // Native generated IDs stop at71, although the catalogue still loads72 definitions.
    static constexpr std::array<uint32_t, 11> tier3 = {1, 22, 36, 37, 38, 42, 45, 56, 57, 58, 62};
    static constexpr std::array<uint32_t, 34> tier5 = {
        1, 2, 18, 19, 20, 21, 22, 23, 26, 27, 28, 29, 30, 31, 32, 33, 34, 36,
        37, 38, 42, 43, 44, 47, 48, 49, 51, 52, 53, 54, 55, 58, 66, 71
    };
    if (tier == 3)
        return std::ranges::find(tier3, special) != tier3.end();
    return std::ranges::find(tier5, special) != tier5.end();
}

static void expectNativeDomains(const Party &party) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value()); // The durable gate uses the player default.
    ASSERT_EQ(party.pCharacters.rosterSize(), 50u);
    // Original roster item multisets include intentional duplicates.
    constexpr std::array<std::array<int, 10>, 4> expectedIds = {{{138, 139, 140, 148, 180, 181, 182, 225, 226, 229},
        {138, 139, 140, 148, 180, 181, 182, 225, 226, 229},
        {142, 142, 143, 148, 231, 234, 258, 259, 260, 261},
        {138, 139, 140, 148, 248, 249, 252, 253, 263, 271}}};
    int mandatory = 0;
    for (size_t index = 0; index < kRosters.size(); ++index) {
        const int roster = kRosters[index];
        SCOPED_TRACE(roster);
        const auto &body = party.pCharacters.rosterAt(roster);
        const auto &binding = party.pCharacters.mm8BindingForRoster(roster);
        EXPECT_EQ(binding.instanceId, fmt::format("mm8:roster-{}", roster));
        EXPECT_EQ(binding.definitionId, binding.instanceId);
        EXPECT_EQ(binding.definitionVersion, 1u);
        EXPECT_EQ(mm8::characterClassIdentity(body), (mm8::ClassFormIdentity{index < 2 ? 14 : 15, std::nullopt}));
        EXPECT_FALSE(body.mm8Appearance);
        EXPECT_EQ(body.mm8RosterReceiptBit, 400 + roster);
        EXPECT_EQ(body.mm8SpellbookPage, 11);
        std::vector<int> ids;
        int equipment = 0;
        for (const auto entry : body.inventory.entries()) {
            const int id = std::to_underlying(entry->itemId);
            ids.push_back(id);
            ASSERT_TRUE(entry->mm8RawRecord);
            EXPECT_TRUE(entry->IsIdentified());
            EXPECT_FALSE(entry->mm6RawRecord);
            const auto raw = captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
            EXPECT_EQ(raw.rawDword(MM8ItemDword::NUMBER), static_cast<uint32_t>(id));
            if (id < 137 || id > 151)
                continue;
            ++equipment;
            const auto standard = raw.rawDword(MM8ItemDword::ENCHANTMENT);
            const auto strength = raw.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH);
            const auto special = raw.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT);
            if (roster == 8) {
                EXPECT_EQ(standard, 0u); // Native TL1zero-Standard gate remains plain even in forced mode.
                EXPECT_EQ(strength, 0u);
                EXPECT_EQ(special, 0u);
            } else {
                EXPECT_NE(standard != 0, special != 0); // Exactly one native enchantment branch.
                const int tier = roster == 16 ? 2 : roster == 24 ? 3 : 5;
                EXPECT_TRUE(nativeDragonGearEnchantmentAllowed(tier, standard, strength, special))
                    << fmt::format("item={} tier={} standard={} strength={} special={}", id, tier, standard, strength, special);
                mandatory += (standard != 0) != (special != 0);
            }
        }
        std::ranges::sort(ids);
        EXPECT_EQ(ids, std::vector<int>(expectedIds[index].begin(), expectedIds[index].end()));
        EXPECT_EQ(equipment, 4);
    }
    EXPECT_EQ(mandatory, 12);
}

} // namespace forced_initial_profile

GAME_TEST(MM8ChestProfile, DISABLED_WriteProfile) {
    // A sprung trap and an item taken from the temple chest must reach an ordinary Save menu save as the chest's
    // untrapped flags, every native item record and grid word, and the exact item in the hero's pack.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    enterAbandonedTemple(game);
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(*pParty));
    const auto originalDragons = forced_initial_profile::liveReceipts();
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
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(saved->party()));
    EXPECT_EQ(forced_initial_profile::rawReceipts(saved->originalPacket()), originalDragons);
    EXPECT_EQ(forced_initial_profile::liveReceipts(), originalDragons);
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
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(session->party()));
    const auto originalDragons = forced_initial_profile::rawReceipts(session->originalPacket());
    const Chest_MM7 savedChest = savedTempleChest(*session);
    const std::vector<std::string> savedPack = packSignatures(session->party());
    EXPECT_EQ(savedChest.flags, std::to_underlying(CHEST_ITEMS_PLACED));
    const int taken = firstPackableIndex(savedChest);
    const ChestReceipt expectedChest = withoutItem(savedChest, taken);
    const auto expectedItems = withoutSignature(chestSignatures(savedChest), taken);
    const std::vector<std::string> expectedPack = withTaken(savedPack, savedChest, taken);
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(*pParty));
    EXPECT_EQ(forced_initial_profile::liveReceipts(), originalDragons);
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
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(quick->party()));
    EXPECT_EQ(forced_initial_profile::rawReceipts(quick->originalPacket()), originalDragons);
    EXPECT_EQ(forced_initial_profile::liveReceipts(), originalDragons);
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
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(first->party()));
    const auto originalDragons = forced_initial_profile::rawReceipts(first->originalPacket());
    const Chest_MM7 firstChest = savedTempleChest(*first);
    const int taken = firstPackableIndex(firstChest);
    const ChestReceipt expectedChest = withoutItem(firstChest, taken);
    const auto expectedItems = withoutSignature(chestSignatures(firstChest), taken);
    const std::vector<std::string> expectedPack = withTaken(packSignatures(first->party()), firstChest, taken);
    const auto retained = savedSession("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(retained->party()));
    EXPECT_EQ(forced_initial_profile::rawReceipts(retained->originalPacket()), originalDragons);
    const Chest_MM7 retainedChest = savedTempleChest(*retained);
    EXPECT_EQ(receiptOf(retainedChest), expectedChest);
    EXPECT_EQ(chestSignatures(retainedChest), expectedItems);
    EXPECT_EQ(packSignatures(retained->party()), expectedPack);
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(forced_initial_profile::expectNativeDomains(*pParty));
    EXPECT_EQ(forced_initial_profile::liveReceipts(), originalDragons);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_EQ(receiptOf(liveTempleChest()), expectedChest);
    EXPECT_EQ(chestSignatures(vChests[kTempleChest]), expectedItems);
    EXPECT_EQ(packSignatures(*pParty), expectedPack);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
