#pragma once

#include <optional>
#include <span>
#include <vector>

#include "Engine/Objects/ItemEnums.h"
#include "Engine/PartyEnums.h"

struct Party;

namespace mm8 {
class Executable;

struct SeerRecovery {
    QuestBit questBit;
    ItemId item;
};

/** The Seer's lost-item topic, as `MM8-Rel.exe` answers it at `0x4B2AC7`. */
struct SeerRules {
    int topic;
    int refusedText; // pNPCTopics index.
    int recoveredText; // pNPCTopics index.
    std::vector<SeerRecovery> recoveries;
};

/** A side quest item that the Seer's native table lacks, returned under `gameplay.fix_mm8_lost_side_quest_items`. */
struct SeerSideQuestRecovery {
    QuestBit lostBit; // The item's "I lost it" bit in quests.txt, cleared by the hand-in.
    QuestBit openBit; // Set while the quest that wants the item is open.
    ItemId item;
};

SeerRules decodeSeerRules(const Executable &exe);
const SeerRules &seerRules();

/**
 * @param party                         Party to check.
 * @return                              Item of the first native recovery whose quest bit is set and whose item no
 *                                      active member and no cursor holds.
 */
std::optional<ItemId> seerLostQuestItem(const Party &party);

std::span<const SeerSideQuestRecovery> seerSideQuestRecoveries();

/**
 * Sets the item's "I lost it" bit when it is one of `seerSideQuestRecoveries()` and
 * `gameplay.fix_mm8_lost_side_quest_items` is on.
 *
 * @param party                         Party that now holds the item.
 * @param item                          The item.
 */
void recordSideQuestItemHeld(Party *party, ItemId item);

/**
 * Reads the same places as `seerLostArtifact`.
 *
 * @param party                         Party to check.
 * @return                              Item of the first of `seerSideQuestRecoveries()` whose lost bit and open bit are
 *                                      both set and that no copy of is tracked anywhere. `std::nullopt` when there is
 *                                      none, or when a parked map can't be read.
 */
std::optional<ItemId> seerLostSideQuestItem(const Party &party);

/**
 * Reads the party, Storage and shop stock, and the ground items, chests and monsters of the loaded map and of every
 * map parked in `pMapDeltas`.
 *
 * @param party                         Party to check.
 * @return                              Lowest artifact or relic that the party held, or that a loot roll made, that
 *                                      wasn't sold and that no copy of is tracked anywhere. `std::nullopt` when there
 *                                      is none, or when a parked map can't be read.
 */
std::optional<ItemId> seerLostArtifact(const Party &party);

/**
 * Answers the Seer's topic. The first lost quest item of her native table, or else the first lost side quest item
 * under `gameplay.fix_mm8_lost_side_quest_items`, or else the first lost artifact or relic, goes to the cursor through
 * the first member's item-in-hands AddVariable, as at `0x4B2B6A`.
 *
 * @param party                         The live party.
 * @return                              pNPCTopics index of the Seer's reply.
 */
int answerSeer(Party *party);

} // namespace mm8
