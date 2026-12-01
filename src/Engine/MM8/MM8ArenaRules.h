#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Engine/ArenaEnums.h"
#include "Engine/Objects/MonsterEnums.h"

#include "Library/Geometry/Vec.h"

class RandomEngine;

namespace mm8 {

class Executable;

/** Copied native executable operands. Monster identities remain the selected MM8 table's identities. */
struct ArenaRules {
    std::vector<bool> excludedMonsters;
    std::array<Vec3i, 20> placements;
    std::array<int, 4> rewardMultipliers;
    std::array<int, 4> countMinimum;
    std::array<int, 4> countRandomRange;
    int minimumLevel;
    int maximumLevel;
    int sampledKinds;
    int actorLimit;
};

struct ArenaMonsterBinding {
    MonsterId id;
    int level;
    int aiType;
};

/** All allocation and candidate checks happen here, before any random draw. */
struct ArenaFightPreparation {
    ArenaLevel tier;
    uint32_t reward;
    int countMinimum;
    int countRandomRange;
    int sampledKinds;
    std::vector<MonsterId> candidates;
};

struct ArenaFightPlan {
    std::array<MonsterId, 20> monsters = {};
    int count = 0;
    uint32_t reward = 0;
};

ArenaRules decodeArenaRules(const Executable &exe);
const ArenaRules &arenaRules();
ArenaFightPreparation prepareArenaFight(const ArenaRules &rules, ArenaLevel tier, int maximumOccupiedLevel,
                                        std::span<const ArenaMonsterBinding> monsters);
/** Fixed-capacity output: sampled kinds with replacement, then count, then each monster in native order. */
ArenaFightPlan rollArenaFight(const ArenaFightPreparation &preparation, RandomEngine &random);

struct ArenaReward {
    uint32_t gold;
    uint8_t wins;
    int nativeAward;
};

/** Native unsigned32 carried gold and unsigned8 victory counts both wrap, without hireling modifiers. */
ArenaReward prepareArenaReward(ArenaLevel tier, uint32_t prize, uint32_t carriedGold, uint8_t wins);

} // namespace mm8
