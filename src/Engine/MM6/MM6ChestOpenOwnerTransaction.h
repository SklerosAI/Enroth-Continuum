#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM6/MM6ChestFirstOpenTransaction.h"
#include "Engine/MM6/MM6ChestLiveOwnerAdapter.h"
#include "Engine/MM6/MM6ChestTrapDecision.h"

namespace mm6 {

/**
 * What the original MM6 chest opening at 0x41e4f0 reads to decide on a trapped chest.
 */
struct ChestTrapCheck {
    bool activeCharacter = false;
    std::optional<int> mapDifficulty; // Lock column of the map, empty for a map missing from the map table.
    int disarmScore = 0; // Active character's score from `stageChestDisarmScore`.
    bool clickedObject = false; // Whether the chest was clicked through a decoration or a face.
};

struct ChestOpenOwnerCandidate {
    std::vector<Chest> chests;
    std::vector<std::uint8_t> deltaBytes;
    std::uint32_t nextLcgState = 0;
    std::array<std::uint8_t, 30> generatedArtifactFlags = {};
    bool placed = false;
    Item heldItem; // Cursor after a pickup or deposit.
    int partyGold = 0; // With the gold pile taken out of the chest, if one was.
    std::optional<ChestTrapDecision> trap; // The disarm attempt, if the opening made one.
    bool trapFired = false; // The trap went off instead of the chest opening.
};

struct DeferredChestLoot {
    MapTreasureLevel mapLevel;
    std::array<std::uint8_t, 30> partyOwnedArtifacts;
};

// The live chest can have a world position after load. Everything else must
// still agree with the authoritative raw map record before first placement.
inline bool chestMatchesOpenRecord(const Chest &chest, const ChestRecord &record) {
    Chest_MM7 live{};
    snapshotChest(chest, &live);
    if (live.chestTypeId != readChest16(record, 0) || live.flags != readChest16(record, 2))
        return false;
    const auto grid = decodeChestGridWire(GameTitle::MM6, record);
    if (!grid || !std::equal(grid->begin(), grid->begin() + CHEST_PAGE_CELLS, live.inventoryMatrix.begin()))
        return false;
    for (int slot = 0; slot < 140; ++slot)
        if (std::memcmp(&live.items[slot], record.data() + 4 + slot * 28, 24) != 0)
            return false;
    return true;
}

/**
 * Stages opening one MM6 chest, or moving an item to or from one of its pages, against the active sidecar. No GUI,
 * trap effect or inherited MM7 generator is invoked.
 *
 * Opening places the items first. A trapped chest then makes the active character's disarm attempt. A disarmed trap
 * is gone and the chest opens. A trap that goes off is gone too, but the chest stays shut. When the chest wasn't
 * clicked through a decoration or a face, a trap that would go off stays armed and the chest opens.
 *
 * @param binding                       Live chests, sidecar, chest title state and overflow policy.
 * @param chestIndex                    Chest to open.
 * @param dchest                        Contents of `dchest.bin`.
 * @param iconLookup                    Item icon sizes, for the first placement.
 * @param action                        Whether to open, take an item or place the held item.
 * @param gridPoint                     Cell to take from or place at.
 * @param trapCheck                     Disarm inputs for opening a trapped chest. Without them a trapped chest
 *                                      refuses to open.
 * @param page                          Chest page of `gridPoint`, 0 for the first.
 * @param partyGold                     Party's gold before the action.
 * @param netGoldCredit                 What the party keeps of the gold pile at `gridPoint`, empty unless the cell
 *                                      holds one.
 * @param inspection                    Optional slot and inspected copy; only native identification/repair flags
 *                                      may change, without taking the item or triggering another trap attempt.
 * @param heldItem                      Cursor item to deposit, empty for other actions.
 * @param deferredLoot                  Generation inputs when this chest still has unresolved random markers.
 * @return                              The chests, sidecar, chest RNG, taken item, party gold and trap outcome after
 *                                      the action, or empty if anything refuses.
 */
inline std::optional<ChestOpenOwnerCandidate> stageChestOpenOwner(
    const ChestLiveBinding &binding, int chestIndex, std::span<const std::uint8_t> dchest,
    const ChestIconLookup &iconLookup, ChestInteractionAction action = ChestInteractionAction::OpenOnly,
    Pointi gridPoint = {}, const std::optional<ChestTrapCheck> &trapCheck = std::nullopt, int page = 0, int partyGold = 0,
    std::optional<int> netGoldCredit = std::nullopt, const std::optional<std::pair<int, Item>> &inspection = std::nullopt,
    const Item &heldItem = {}, const std::optional<DeferredChestLoot> &deferredLoot = std::nullopt) {
    if (binding.title != GameTitle::MM6 || !binding.chests || binding.chests->size() != 20 ||
        !binding.deltaBytes || binding.deltaBytes->empty() || !binding.titleState ||
        !binding.titleState->ready || chestIndex < 0 || chestIndex >= 20 ||
        (binding.levelType != LEVEL_INDOOR && binding.levelType != LEVEL_OUTDOOR) ||
        (binding.levelType == LEVEL_INDOOR && !binding.indoorBase))
        return std::nullopt;
    try {
        const Blob retained = Blob::copy(binding.deltaBytes->data(), binding.deltaBytes->size());
        MM6IndoorSnapshot indoorWire;
        OutdoorDeltaWire outdoorWire;
        ChestRecordSet records{};
        if (binding.levelType == LEVEL_INDOOR) {
            indoorWire = deserializeMM6IndoorDelta(retained, *binding.indoorBase);
            const auto &section = indoorWire.section(MM6IndoorSectionKind::Chests);
            if (section.count != 20 || !copyChestRecords(
                    {static_cast<const std::uint8_t *>(section.bytes.data()), section.bytes.size()},
                    &records))
                return std::nullopt;
        } else {
            outdoorWire = decodeOutdoorDelta(
                {static_cast<const std::uint8_t *>(retained.data()), retained.size()});
            if (outdoorWire.chestCount != 20 ||
                !copyChestRecords(outdoorWire.part(OutdoorDeltaPart::Chests), &records))
                return std::nullopt;
        }
        if (!chestMatchesOpenRecord((*binding.chests)[chestIndex], records[chestIndex]))
            return std::nullopt;
        ChestFirstOpenInput input;
        input.title = GameTitle::MM6;
        input.record = records[chestIndex];
        if (inspection) {
            const auto &[slot, inspected] = *inspection;
            if (action != ChestInteractionAction::OpenOnly || slot < 0 || slot >= 140 || !(readChest16(input.record, 2) & 2u))
                return std::nullopt;
            const InventoryConstEntry original = (*binding.chests)[chestIndex].inventory.entry(slot);
            if (!original || !original->mm6RawRecord || inspected.mm6RawRecord != original->mm6RawRecord ||
                (original->IsIdentified() && !inspected.IsIdentified()) || (!original->IsBroken() && inspected.IsBroken()) ||
                ((static_cast<std::uint32_t>(original->flags) ^ static_cast<std::uint32_t>(inspected.flags)) & ~3u))
                return std::nullopt;
            const auto source = std::span(input.record).subspan(4 + slot * 28, 28);
            if (!std::equal(source.begin(), source.end(), original->mm6RawRecord->begin()))
                return std::nullopt;
            Item normalized = inspected;
            normalized.flags = original->flags;
            Item_MM7 before{}, after{};
            snapshot(*original, &before, tags::context<ItemSlot>(ITEM_SLOT_INVALID));
            snapshot(normalized, &after, tags::context<ItemSlot>(ITEM_SLOT_INVALID));
            if (std::memcmp(&before, &after, sizeof(before)) != 0)
                return std::nullopt;
            // Inspection changes only the two native condition bits, preserving all opaque source bytes.
            writeChest32(input.record, 4 + slot * 28 + 20, static_cast<std::uint32_t>(inspected.flags));
        }
        input.chestIndex = chestIndex;
        input.dchest = dchest;
        input.lcgState = binding.titleState->lcgState;
        input.iconLookup = iconLookup;
        input.action = action;
        input.overflow = binding.overflow;
        input.questItemsFirst = binding.questItemsFirst;
        input.page = page;
        input.gridPoint = gridPoint;
        input.partyGold = partyGold;
        input.netGoldCredit = netGoldCredit;
        input.heldItem = heldItem;
        ChestOpenOwnerCandidate result;
        result.generatedArtifactFlags = binding.titleState->generatedArtifactFlags;
        if (deferredLoot) {
            ChestRecordGenerationInput generation;
            generation.title = binding.title;
            generation.mapTreasureLevel = deferredLoot->mapLevel;
            generation.records[chestIndex] = input.record;
            generation.rngState = input.lcgState;
            generation.partyOwnedArtifactFlags = deferredLoot->partyOwnedArtifacts;
            generation.generatedArtifactFlags = result.generatedArtifactFlags;
            if (binding.collectedArtifactFlags)
                generation.collectedArtifactFlags = *binding.collectedArtifactFlags;
            const auto generated = stageChestRecordGeneration(generation, *pItemTable);
            if (!generated)
                return std::nullopt;
            input.record = generated->records[chestIndex];
            input.lcgState = generated->nextRngState;
            result.generatedArtifactFlags = generated->generatedArtifactFlags;
        }
        const auto opened = stageChestFirstOpenInteraction(input);
        if (!opened || opened->itemTaken != (action == ChestInteractionAction::TakeGridItem))
            return std::nullopt;

        ChestRecord record = opened->record;
        result.nextLcgState = opened->nextLcgState;
        if (!inspection && action == ChestInteractionAction::OpenOnly && (readChest16(record, 2) & 1u)) {
            if (!trapCheck)
                return std::nullopt;
            if (trapCheck->activeCharacter && trapCheck->mapDifficulty) {
                result.trap = stageChestTrapDecision(GameTitle::MM6, record, true, trapCheck->disarmScore,
                                                     *trapCheck->mapDifficulty, result.nextLcgState);
                if (!result.trap)
                    return std::nullopt;
                result.nextLcgState = result.trap->nextLcgState;
                result.trapFired = !result.trap->disarmed && trapCheck->clickedObject;
                if (result.trap->disarmed || result.trapFired)
                    writeChest16(record, 2, static_cast<std::uint16_t>(readChest16(record, 2) & ~1u));
            }
        }

        auto projection = stageChestRuntimeProjection(GameTitle::MM6, record, chestIndex);
        if (!projection)
            return std::nullopt;
        projection->chest.position = (*binding.chests)[chestIndex].position;

        result.chests = *binding.chests;
        result.chests[chestIndex] = std::move(projection->chest);
        result.placed = opened->placed;
        result.heldItem = opened->heldItem;
        result.partyGold = opened->partyGold;
        if (binding.levelType == LEVEL_INDOOR) {
            const auto &section = indoorWire.section(MM6IndoorSectionKind::Chests);
            std::string bytes(static_cast<const char *>(section.bytes.data()), section.bytes.size());
            std::memcpy(bytes.data() + 4 + chestIndex * CHEST_WIRE_SIZE,
                        record.data(), CHEST_WIRE_SIZE);
            indoorWire.replaceSection(MM6IndoorSectionKind::Chests, Blob::fromString(std::move(bytes)));
            Blob encoded = serializeMM6Indoor(indoorWire);
            result.deltaBytes.assign(static_cast<const std::uint8_t *>(encoded.data()),
                                     static_cast<const std::uint8_t *>(encoded.data()) + encoded.size());
        } else {
            auto section = outdoorWire.part(OutdoorDeltaPart::Chests);
            std::memcpy(section.data() + 4 + chestIndex * CHEST_WIRE_SIZE,
                        record.data(), CHEST_WIRE_SIZE);
            result.deltaBytes = encodeOutdoorDelta(outdoorWire);
        }
        return result;
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

inline bool applyChestOpenOwner(const ChestLiveBinding &binding, int chestIndex,
                                std::span<const std::uint8_t> dchest,
                                const ChestIconLookup &iconLookup) {
    auto staged = stageChestOpenOwner(binding, chestIndex, dchest, iconLookup);
    if (!staged)
        return false;
    binding.chests->swap(staged->chests);
    binding.deltaBytes->swap(staged->deltaBytes);
    binding.titleState->lcgState = staged->nextLcgState;
    return true;
}

}  // namespace mm6
