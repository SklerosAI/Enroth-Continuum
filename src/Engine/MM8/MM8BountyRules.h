#pragma once

#include "Core/Time/Time.h"
#include "Engine/Objects/MonsterEnums.h"

class RandomEngine;
namespace mm8 {
class Executable;

struct BountyRules {
    int npcTopic;
    int npcMonsterCount;
    int npcExcludedFirst;
    int npcExcludedLast;
    int rewardMultiplier;
    int nativeAward;
    int firstTownHall;
    int progressRandomRange;
};

BountyRules decodeBountyRules(const Executable &exe);
const BountyRules &bountyRules();
/** The original strict expiry comparison keeps an offer valid at its exact deadline. */
Time nextBountyMonth(Time now);
/** NPC rejection draws and town-hall progress/target draws retain their separate native policies. */
MonsterId rollBountyTarget(const BountyRules &rules, RandomEngine &random, bool npc, int houseMonsterCount);

} // namespace mm8
