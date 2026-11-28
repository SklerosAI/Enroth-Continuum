#include "MM6RawPartyInventoryStage.h"

#include <cstddef>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "Engine/Engine.h"
#include "Utility/String/Format.h"

#include "MM6BoundedPartyInventoryProjection.h"

namespace mm6 {
namespace {

void requireMM6(const ItemTable &table, GameTitle title) {
    if (title != GameTitle::MM6 || pItemTable != &table ||
        (engine && engine->gameTitle() != GameTitle::MM6))
        throw std::runtime_error("MM6 raw inventory stage requires a title-local item table");
}

} // namespace

StagedRawPartyInventories stageRawPartyInventories(
    const Party &baseline, const RawInventoryFields &raw,
    const ItemTable &table, GameTitle title) {
    requireMM6(table, title);
    auto projected = stageBoundedPartyInventory(raw, table, title);
    if (!projected)
        throw std::runtime_error("MM6 raw inventory has unsupported item semantics or placement");

    Party party = baseline;
    for (std::size_t index = 0; index < party.pCharacters.size(); ++index)
        party.pCharacters[index].inventory = projected->inventory(index);
    return {std::move(party), raw};
}

RawInventoryFields captureRawPartyInventories(
    const StagedRawPartyInventories &staged,
    const ItemTable &table, GameTitle title) {
    requireMM6(table, title);
    auto projected = stageBoundedPartyInventory(staged.raw, table, title);
    if (!projected)
        throw std::runtime_error("MM6 raw inventory source is no longer projectable");
    RawInventoryFields result;
    result.ready = true;
    for (std::size_t character = 0; character < staged.party.pCharacters.size(); ++character) {
        auto inventory = stageBoundedInventory(staged.raw.characters[character], table, title);
        inventory->inventory() = staged.party.pCharacters[character].inventory;
        auto captured = captureBoundedInventory(*inventory, table, title);
        if (!captured) {
            for (InventoryConstEntry entry : inventory->inventory().entries()) {
                const auto refuse = [&](std::string_view reason) {
                    return std::runtime_error(fmt::format("MM6 character {} inventory record {}: {}",
                        character + 1, entry.index(), reason));
                };
                if (!entry->mm6RawRecord)
                    throw refuse("item lost its native record");
                auto item = stageBoundedItem(*entry->mm6RawRecord, table, title);
                if (!item)
                    throw refuse("unsupported native item record");
                setBoundedItem(*item, *entry);
                if (!captureBoundedItem(*item, table, title))
                    throw refuse("runtime item fields do not match their native record");
                if (entry.zone() == INVENTORY_ZONE_EQUIPMENT &&
                    entry->mm6RawRecord->bodyLocationRaw() != std::to_underlying(entry.slot()))
                    throw refuse("equipment slot does not match its native body location");
            }
            throw std::runtime_error(fmt::format("MM6 character {} inventory placement is not reversible", character + 1));
        }
        result.characters[character] = std::move(*captured);
    }
    return result;
}

} // namespace mm6
