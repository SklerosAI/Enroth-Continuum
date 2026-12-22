#pragma once

#include <array>
#include <optional>
#include <span>

#include "Arcomage/Arcomage.h"

#include "Engine/Objects/Item.h"

class EvtProgram;
struct Chest_MM7;

namespace mm8 {
class Executable;

inline constexpr int kFirstArcomageTavern = 107;
inline constexpr int kLastArcomageTavern = 117;
inline constexpr int kArcomageActiveQuest = 173;
inline constexpr int kArcomageChampionQuest = 174;
inline constexpr int kArcomageRewardQuest = 175;
inline constexpr int kArcomageChampionAward = 41;
using ArcomageCards = std::array<ArcomageCard, 102>;
using ArcomageDeckCards = std::array<int, 123>;
using ArcomageConditions = std::array<ArcomageStartConditions, 11>;

/** Native 108-byte records, decoded from the recognized executable rather than MM7's smaller card set. */
ArcomageCards decodeArcomageCards(const Executable &exe);
const ArcomageCards &arcomageCards();
/** Native deck order before shuffling, retaining the original duplicate-card distribution. */
ArcomageDeckCards arcomageDeck();

bool isArcomageTavern(HouseId house);
ArcomageConditions decodeArcomageConditions(const Executable &exe);
const ArcomageStartConditions &arcomageStartConditions(HouseId house);
/** Records an actual completed match, using the native venue rewards and championship ledger. */
void recordArcomageGameResult(HouseId house, bool playerWon);
/** Recognizes the shipped Ravenshore reward event without replacing it or its chest contents. */
bool isArcomageRewardChest(int mapId, int chestId, const EvtProgram &events);
/** Adds the ring after the native championship hand-in, preserving every original chest item. */
void prepareWarlordReward(int chestId);

/**
 * @param chests                        The current map's chests as its delta stored them, before a refill.
 * @return                              The claimed Warlord's Ring that the party put back into the Ravenshore reward
 *                                      chest, or empty if there is none.
 */
std::optional<Item> storedWarlordRing(std::span<const Chest_MM7> chests);

/**
 * Puts a ring that `storedWarlordRing` found back into the refilled reward chest, onto a later page if the grid is
 * full.
 *
 * @param ring                          The stored ring.
 */
void restoreStoredWarlordRing(const Item &ring);

} // namespace mm8
