#include "MM8ArcomageRules.h"

#include <algorithm>
#include <cstdint>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/HouseTable.h"

#include "Utility/Exception.h"

namespace mm8 {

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
        if (!won) {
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

} // namespace mm8
