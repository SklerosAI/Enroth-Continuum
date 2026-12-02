#pragma once

#include <array>
#include <cstdint>
#include <deque>

#include "Engine/ArenaEnums.h"
#include "Engine/MM8/MM8ArenaRules.h"

class Actor;
struct Party;

namespace mm8 {

/** Validates every candidate/template and capacity, then publishes a whole fight and its gameplay RNG together. */
uint32_t startArenaFight(ArenaLevel tier);
bool arenaFightComplete(const std::deque<Actor> &actors);

struct ArenaClaim {
    ArenaReward reward;
    std::array<bool, 5> newAwards = {};
    int occupiedCount = 0;
};

/** Scalar/award publication only. The caller owns the same-session fight receipt and subsequent feedback. */
ArenaClaim claimArenaReward(Party *party, ArenaLevel tier, uint32_t prize);

} // namespace mm8
