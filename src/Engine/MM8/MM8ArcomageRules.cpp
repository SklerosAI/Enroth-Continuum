#include "MM8ArcomageRules.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/HouseTable.h"

#include "Utility/Exception.h"

#include "Utility/AcceptanceRed.h"

namespace mm8 {

ArcomageCards decodeArcomageCards(const Executable &exe) {
    // MM8-Rel.exe 0x409805 indexes 102 records at 0x4F2228 with a 108-byte stride.
    // Its atlas uses four rows per resource. The slot in each record is authoritative.
    constexpr std::array<std::pair<int, int8_t ArcomageCard::*>, 67> byteFields = {{
        {36, &ArcomageCard::card_resource_type},
        {37, &ArcomageCard::needed_quarry_level},
        {38, &ArcomageCard::needed_magic_level},
        {39, &ArcomageCard::needed_zoo_level},
        {40, &ArcomageCard::needed_bricks},
        {41, &ArcomageCard::needed_gems},
        {42, &ArcomageCard::needed_beasts},
        {48, &ArcomageCard::field_30},
        {49, &ArcomageCard::draw_extra_card_count},
        {50, &ArcomageCard::to_player_quarry_lvl},
        {51, &ArcomageCard::to_player_magic_lvl},
        {52, &ArcomageCard::to_player_zoo_lvl},
        {53, &ArcomageCard::to_player_bricks},
        {54, &ArcomageCard::to_player_gems},
        {55, &ArcomageCard::to_player_beasts},
        {56, &ArcomageCard::to_player_buildings},
        {57, &ArcomageCard::to_player_wall},
        {58, &ArcomageCard::to_player_tower},
        {59, &ArcomageCard::to_enemy_quarry_lvl},
        {60, &ArcomageCard::to_enemy_magic_lvl},
        {61, &ArcomageCard::to_enemy_zoo_lvl},
        {62, &ArcomageCard::to_enemy_bricks},
        {63, &ArcomageCard::to_enemy_gems},
        {64, &ArcomageCard::to_enemy_beasts},
        {65, &ArcomageCard::to_enemy_buildings},
        {66, &ArcomageCard::to_enemy_wall},
        {67, &ArcomageCard::to_enemy_tower},
        {68, &ArcomageCard::to_pl_enm_quarry_lvl},
        {69, &ArcomageCard::to_pl_enm_magic_lvl},
        {70, &ArcomageCard::to_pl_enm_zoo_lvl},
        {71, &ArcomageCard::to_pl_enm_bricks},
        {72, &ArcomageCard::to_pl_enm_gems},
        {73, &ArcomageCard::to_pl_enm_beasts},
        {74, &ArcomageCard::to_pl_enm_buildings},
        {75, &ArcomageCard::to_pl_enm_wall},
        {76, &ArcomageCard::to_pl_enm_tower},
        {77, &ArcomageCard::field_4D},
        {78, &ArcomageCard::can_draw_extra_card2},
        {79, &ArcomageCard::to_player_quarry_lvl2},
        {80, &ArcomageCard::to_player_magic_lvl2},
        {81, &ArcomageCard::to_player_zoo_lvl2},
        {82, &ArcomageCard::to_player_bricks2},
        {83, &ArcomageCard::to_player_gems2},
        {84, &ArcomageCard::to_player_beasts2},
        {85, &ArcomageCard::to_player_buildings2},
        {86, &ArcomageCard::to_player_wall2},
        {87, &ArcomageCard::to_player_tower2},
        {88, &ArcomageCard::to_enemy_quarry_lvl2},
        {89, &ArcomageCard::to_enemy_magic_lvl2},
        {90, &ArcomageCard::to_enemy_zoo_lvl2},
        {91, &ArcomageCard::to_enemy_bricks2},
        {92, &ArcomageCard::to_enemy_gems2},
        {93, &ArcomageCard::to_enemy_beasts2},
        {94, &ArcomageCard::to_enemy_buildings2},
        {95, &ArcomageCard::to_enemy_wall2},
        {96, &ArcomageCard::to_enemy_tower2},
        {97, &ArcomageCard::to_pl_enm_quarry_lvl2},
        {98, &ArcomageCard::to_pl_enm_magic_lvl2},
        {99, &ArcomageCard::to_pl_enm_zoo_lvl2},
        {100, &ArcomageCard::to_pl_enm_bricks2},
        {101, &ArcomageCard::to_pl_enm_gems2},
        {102, &ArcomageCard::to_pl_enm_beasts2},
        {103, &ArcomageCard::to_pl_enm_buildings2},
        {104, &ArcomageCard::to_pl_enm_wall2},
        {105, &ArcomageCard::to_pl_enm_tower2},
        {106, &ArcomageCard::field_6A},
        {107, &ArcomageCard::field_6B},
    }};
    ArcomageCards result{};
    std::array<bool, 120> slots{};
    for (size_t index = 0; index < result.size(); ++index) {
        const uint32_t address = 0x4F2228 + 108 * index;
        ArcomageCard &card = result[index];
        const auto name = exe.string(address);
        const int slot = exe.i32(address + 32);
        const int resource = exe.u8(address + 36);
        const int discard = exe.u8(address + 43);
        const int check = exe.i32(address + 44);
        const bool knownCheck = (check >= 0 && check <= 20) || check == std::to_underlying(CHECK_TOWER_GREATER_THAN_ENEMY_WALL);
        if (!name || name->empty() || name->size() >= sizeof(card.pCardName) ||
            slot < 0 || slot >= 120 || slot % 40 >= 34 || slots[slot] ||
            resource != slot / 40 + 1 || discard > 1 || !knownCheck)
            throw Exception("'{}' has an invalid Arcomage card at 0x{:X}", exe.displayPath(), address);
        std::ranges::copy(*name, card.pCardName);
        card.slot = slot;
        card.can_be_discarded = discard != 0;
        card.compare_param = static_cast<ArcomageCheck>(check);
        for (const auto &[offset, member] : byteFields)
            card.*member = exe.i8(address + offset);
        slots[slot] = true;
    }
    return result;
}

const ArcomageCards &arcomageCards() {
    static const ArcomageCards cards = decodeArcomageCards(executable());
    return cards;
}

ArcomageDeckCards arcomageDeck() {
    // MM8-Rel.exe 0x40AF6A..0x40AFDF repeats these positions in its 123-card master deck.
    constexpr std::array duplicatePositions = {2, 4, 8, 11, 15, 20, 25, 35, 38, 40, 46,
                                              48, 54, 59, 71, 73, 77, 81, 83, 86, 91};
    ArcomageDeckCards result;
    int card = 0;
    for (size_t position = 0; position < result.size(); ++position) {
        result[position] = card;
        if (std::ranges::find(duplicatePositions, static_cast<int>(position)) == duplicatePositions.end())
            ++card;
    }
    return result;
}

bool isArcomageTavern(HouseId house) {
    return static_cast<int>(house) >= kFirstArcomageTavern && static_cast<int>(house) <= kLastArcomageTavern;
}

ArcomageConditions decodeArcomageConditions(const Executable &exe) {
    ArcomageConditions result;
    // MM8-Rel.exe 0x40AA3E indexes eleven 24-byte records by house - 107.
    constexpr std::uint32_t table = 0x4F4D60;
    for (int index = 0; index < 11; ++index) {
        const std::uint32_t address = table + 24 * index;
        std::array<int16_t, 10> values;
        for (int field = 0; field < 10; ++field) {
            values[field] = exe.i16(address + 2 * field);
            if (values[field] < 0 || values[field] > 1000 || (field < 2 && values[field] == 0))
                throw Exception("'{}' has invalid Arcomage conditions at 0x{:X}", exe.displayPath(), address);
        }
        const int mastery = exe.i32(address + 20);
        if (mastery < 0 || mastery > 2 || values[2] >= values[0] ||
            values[7] >= values[1] || values[8] >= values[1] || values[9] >= values[1])
            throw Exception("'{}' has invalid Arcomage conditions at 0x{:X}", exe.displayPath(), address);
        result[index] = {values[0], values[1], values[2], values[3], values[4], values[5], values[6],
                         values[7], values[8], values[9], mastery};
    }
    return result;
}

const ArcomageStartConditions &arcomageStartConditions(HouseId house) {
    if (!isArcomageTavern(house))
        throw Exception("MM8 house {} is not an Arcomage tavern", static_cast<int>(house));
    static const ArcomageConditions conditions = decodeArcomageConditions(executable());
    return conditions[static_cast<int>(house) - kFirstArcomageTavern];
}

void recordArcomageGameResult(HouseId house, bool playerWon) {
    if (!isArcomageTavern(house))
        throw Exception("MM8 house {} is not an Arcomage tavern", static_cast<int>(house));
    if (playerWon) {
        bool &won = pParty->mm8ArcomageWins[static_cast<int>(house) - kFirstArcomageTavern];
        if (!won || acceptanceRed("arcomage-pay")) {
            won = true;
            pParty->partyFindsGold(houseTable[house].fPriceMultiplier * 100, GOLD_RECEIVE_SHARE);
            for (Character &character : pParty->pCharacters)
                character._achievedAwardsBits.set(static_cast<AwardId>(static_cast<int>(house) - 43));
        }
        const bool champion = std::ranges::all_of(pParty->mm8ArcomageWins, [](bool win) { return win; });
        if (champion)
            pParty->_questBits.set(static_cast<QuestBit>(kArcomageChampionQuest));
        pParty->uNumArcomageWins = std::min(pParty->uNumArcomageWins + 1, 1000000);
    } else {
        pParty->uNumArcomageLoses = std::min(pParty->uNumArcomageLoses + 1, 1000000);
    }
    for (Character &character : pParty->pCharacters)
        character._achievedAwardsBits.set(static_cast<AwardId>(playerWon ? 36 : 37));
}

bool isArcomageRewardChest(int mapId, int chestId, const EvtProgram &events) {
    if (mapId != 2 || chestId != 18 || !events.hasEvent(99))
        return false;
    const auto &event = events.function(99);
    return std::ranges::any_of(event, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_Compare && instruction.data.variable_descr.type == VAR_Award &&
               instruction.data.variable_descr.value == kArcomageChampionAward && instruction.target_step == 4;
    }) && std::ranges::any_of(event, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_OpenChest && instruction.step == 4 && instruction.data.chest_id == 18;
    });
}

void prepareWarlordReward(int chestId) {
    if (engine->gameTitle() != GameTitle::MM8 || pParty->warlordRingClaimed ||
        !isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), chestId, engine->_localEventMap))
        return;
    const bool champion = std::ranges::any_of(pParty->pCharacters, [](const Character &character) {
        return character._achievedAwardsBits[static_cast<AwardId>(kArcomageChampionAward)];
    });
    if (!champion && !pParty->_questBits[static_cast<QuestBit>(kArcomageRewardQuest)])
        return;
    Chest &chest = vChests[chestId];
    if (chest.inventory.find(ITEM_MM8_WARLORDS_RING))
        return;
    Item ring;
    setItemIdIntoNull(&ring, ITEM_MM8_WARLORDS_RING, std::to_underlying(ITEM_IDENTIFIED));
    // Full chests keep all native rewards. Retry after making room; acquisition alone claims the identity.
    chest.inventory.tryAdd(ring);
}

std::optional<Item> storedWarlordRing(std::span<const Chest_MM7> chests) {
    constexpr int rewardChest = 18;
    if (engine->gameTitle() != GameTitle::MM8 || !pParty->warlordRingClaimed || chests.size() <= rewardChest ||
        !isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), rewardChest, engine->_localEventMap))
        return std::nullopt;
    for (const Item_MM7 &record : chests[rewardChest].items) {
        if (record.itemId != std::to_underlying(ITEM_MM8_WARLORDS_RING))
            continue;
        Item ring;
        applyMM8WorldItem(std::bit_cast<MM8ItemRecord>(record), liveInventoryContext(), &ring);
        return ring;
    }
    return std::nullopt;
}

void restoreStoredWarlordRing(const Item &ring) {
    ChestInventory &inventory = vChests[18].inventory;
    if (!inventory.tryAdd(ring) && !inventory.tryStash(ring))
        throw Exception("The refilled Ravenshore reward chest has no record left for the Warlord's Ring");
}

} // namespace mm8
