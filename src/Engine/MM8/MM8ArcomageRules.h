#pragma once

#include <array>

#include "Arcomage/Arcomage.h"

class EvtProgram;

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

} // namespace mm8
