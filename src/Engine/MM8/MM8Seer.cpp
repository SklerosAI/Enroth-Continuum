#include "MM8Seer.h"

#include <algorithm>
#include <array>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Logger/Logger.h"
#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

namespace mm8 {

using ArtifactBits = std::array<bool, 43>;

SeerRules decodeSeerRules(const Executable &exe) {
    // Topic dispatch at 0x4B2C1D, the handler's text loads at 0x4B2AC7 and 0x4B2B4B, its table walk at 0x4B2AE7 and
    // 0x4B2B3A, and the npctext loader's first text field at 0x4774F7.
    if (exe.u8(0x4B2C1D) != 0x81 || exe.u8(0x4B2C1E) != 0xF9 || exe.u8(0x4B2AC7) != 0xA1 ||
        exe.u8(0x4B2B4B) != 0x8B || exe.u8(0x4B2B4C) != 0x0D || exe.u8(0x4B2AE7) != 0xBB ||
        exe.u8(0x4B2B3A) != 0x81 || exe.u8(0x4B2B3B) != 0xFB || exe.u8(0x4774F7) != 0xC7 || exe.u8(0x4774F8) != 0x45)
        throw Exception("MM8 Seer topic needs the native handler instructions");
    const uint32_t texts = exe.u32(0x4774FA);
    const uint32_t refused = exe.u32(0x4B2AC8);
    const uint32_t recovered = exe.u32(0x4B2B4D);
    const uint32_t items = exe.u32(0x4B2AE8);
    const uint32_t end = exe.u32(0x4B2B3C);
    if (refused < texts || recovered < texts || (refused - texts) % 8 || (recovered - texts) % 8 ||
        (refused - texts) / 8 >= 1000 || (recovered - texts) / 8 >= 1000 || end <= items || (end - items) % 8 ||
        (end - items) / 8 > 64)
        throw Exception("MM8 Seer operands are outside their supported domains");
    SeerRules result{exe.i32(0x4B2C1F), static_cast<int>((refused - texts) / 8), static_cast<int>((recovered - texts) / 8), {}};
    for (uint32_t address = items; address < end; address += 8) {
        const int bit = static_cast<uint16_t>(exe.i16(address - 4)); // The handler reads the bit as a word.
        const int item = exe.i32(address);
        if (bit < std::to_underlying(QBIT_FIRST) || bit > std::to_underlying(QBIT_LAST) ||
            item < std::to_underlying(ITEM_FIRST_VALID) || item > std::to_underlying(ITEM_LAST_VALID))
            throw Exception("MM8 Seer recovery table entry is outside its supported domain");
        result.recoveries.push_back({static_cast<QuestBit>(bit), static_cast<ItemId>(item)});
    }
    return result;
}

const SeerRules &seerRules() {
    static const auto result = decodeSeerRules(executable());
    return result;
}

std::optional<ItemId> seerLostQuestItem(const Party &party) {
    for (const SeerRecovery &recovery : seerRules().recoveries) {
        if (!party._questBits[recovery.questBit])
            continue;
        const bool carried = party.pPickedItem.itemId == recovery.item ||
            std::ranges::any_of(party.pCharacters, [&](const Character &member) {
                return static_cast<bool>(member.inventory.find(recovery.item));
            });
        if (!carried)
            return recovery.item;
    }
    return std::nullopt;
}

static void markOwned(ArtifactBits *owned, int number) {
    if (const int index = artifactCollectionIndex(static_cast<ItemId>(number)); index >= 0)
        (*owned)[index] = true;
}

static void markLiveOwners(const Party &party, ArtifactBits *owned) {
    for (const Character &character : party.pCharacters.roster())
        for (InventoryConstEntry entry : character.inventory.entries())
            markOwned(owned, std::to_underlying(entry->itemId));
    markOwned(owned, std::to_underlying(party.pPickedItem.itemId));
    for (const MM8ItemRecord &item : party.mm8Storage)
        markOwned(owned, static_cast<int>(item.rawDword(MM8ItemDword::NUMBER)));
    for (const auto *shops : {&party.standartItemsInShops, &party.specialItemsInShops})
        for (const auto &stock : *shops)
            for (const Item &item : stock)
                markOwned(owned, std::to_underlying(item.itemId));
    for (const SpriteObject &sprite : pSpriteObjects)
        if (sprite.uObjectDescID)
            markOwned(owned, std::to_underlying(sprite.containing_item.itemId));
    for (const Chest &chest : vChests)
        for (InventoryConstEntry entry : chest.inventory.entries())
            markOwned(owned, std::to_underlying(entry->itemId));
    for (const Actor &actor : pActors) {
        if (actor.aiState == Removed)
            continue;
        markOwned(owned, std::to_underlying(actor.carriedItemId));
        for (const Item &item : actor.items)
            markOwned(owned, std::to_underlying(item.itemId));
    }
}

template<class Delta>
static void markParkedOwners(const Delta &delta, ArtifactBits *owned) {
    for (const SpriteObject_MM7 &sprite : delta.spriteObjects)
        if (sprite.objectDescId)
            markOwned(owned, sprite.containing_item.itemId);
    for (const Chest_MM7 &chest : delta.chests)
        for (const Item_MM7 &item : chest.items)
            markOwned(owned, item.itemId);
    for (const Actor_MM7 &actor : delta.actors) {
        if (actor.aiState == std::to_underlying(Removed))
            continue;
        markOwned(owned, actor.carriedItemId);
        for (const Item_MM7 &item : actor.items)
            markOwned(owned, item.itemId);
    }
}

static bool allFound(const ArtifactBits &wanted, const ArtifactBits &owned) {
    for (size_t index = 0; index < wanted.size(); ++index)
        if (wanted[index] && !owned[index])
            return false;
    return true;
}

static void markParkedMaps(const ArtifactBits &wanted, ArtifactBits *owned) {
    if (!engine->_mm8SessionResources)
        throw Exception("MM8 parked maps need the session resources");
    const LodReader &games = engine->_mm8SessionResources->view().originalGames;
    const std::string current = ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    for (const auto &[name, bytes] : pMapDeltas) {
        if (allFound(wanted, *owned))
            return;
        std::string base = ascii::toLower(name);
        const bool indoor = base.ends_with(".dlv");
        if (!indoor && !base.ends_with(".ddm"))
            throw Exception("MM8 parked map {} has no native delta name", name);
        base.replace(base.size() - 3, 3, indoor ? "blv" : "odm");
        if (base == current)
            continue; // The loaded map was read live, its parked delta is from the last visit.
        if (!games.exists(base))
            throw Exception("MM8 parked map {} has no original base", name);
        const Blob baseBytes = games.read(base);
        if (indoor) {
            auto rawBase = std::make_unique<IndoorLocation_MM8>();
            auto rawDelta = std::make_unique<IndoorDelta_MM8>();
            decodeMM8IndoorBase(baseBytes, rawBase.get());
            decodeMM8IndoorDelta(bytes, *rawBase, rawDelta.get());
            markParkedOwners(*rawDelta, owned);
        } else {
            auto rawBase = std::make_unique<OutdoorLocation_MM8>();
            auto rawDelta = std::make_unique<OutdoorDelta_MM8>();
            decodeMM8OutdoorBase(baseBytes, rawBase.get());
            decodeMM8OutdoorDelta(bytes, *rawBase, rawDelta.get());
            markParkedOwners(*rawDelta, owned);
        }
    }
}

std::optional<ItemId> seerLostArtifact(const Party &party) {
    ArtifactBits wanted = {};
    for (size_t index = 0; index < wanted.size(); ++index) {
        const ItemId item = static_cast<ItemId>(500 + index);
        const ItemRarity rarity = pItemTable->items[item].rarity;
        const bool reserved = std::ranges::contains(nativeReservedArtifacts, std::to_underlying(item));
        wanted[index] = (rarity == RARITY_ARTIFACT || rarity == RARITY_RELIC) && !party.mm8ArtifactRecovery.sold[index] &&
            (party.mm8ArtifactRecovery.held[index] || (party.mm8GeneratedArtifacts[index] && !reserved));
    }
    ArtifactBits owned = {};
    markLiveOwners(party, &owned);
    if (allFound(wanted, owned))
        return std::nullopt;
    try {
        if (false)
            markParkedMaps(wanted, &owned);
    } catch (const std::exception &error) {
        MM_ERROR("The Seer can't tell which artifacts are lost: {}", error.what());
        return std::nullopt;
    }
    for (size_t index = 0; index < wanted.size(); ++index)
        if (wanted[index] && !owned[index])
            return static_cast<ItemId>(500 + index);
    return std::nullopt;
}

int answerSeer(Party *party) {
    const SeerRules &rules = seerRules();
    std::optional<ItemId> item = seerLostQuestItem(*party);
    if (!item)
        item = seerLostArtifact(*party);
    if (!item)
        return rules.refusedText;
    addEvtVariable(party->pCharacters[0], VAR_PlayerItemInHands, std::to_underlying(*item));
    return rules.recoveredText;
}

} // namespace mm8
