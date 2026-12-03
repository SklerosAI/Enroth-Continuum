#include "MM8BountyRules.h"

#include <cstdint>
#include <limits>

#include "Engine/MM8/MM8Executable.h"
#include "Library/Random/RandomEngine.h"
#include "Utility/Exception.h"

namespace mm8 {

BountyRules decodeBountyRules(const Executable &exe) {
    // Native NPC579 at4BC140 and town-hall99 at4BD2DA deliberately have different target policies.
    if (exe.u8(0x4BC2B3) != 0x66 || exe.u8(0x4BC2B4) != 0x3D)
        throw Exception("MM8 bounty exclusion needs the native unsigned16 comparison");
    const int excludedLast = exe.u8(0x4BC2B5) | (int(exe.u8(0x4BC2B6)) << 8);
    BountyRules result{exe.i32(0x4BCE58), exe.i32(0x4BC29D), exe.u8(0x4BC162), excludedLast,
        exe.u8(0x4BC2ED), exe.u8(0x4BC300), exe.u8(0x4BD2DF), exe.u8(0x4BD366)};
    if (result.npcTopic < 1 || result.npcMonsterCount < 1 || result.npcMonsterCount > UINT16_MAX ||
        result.npcExcludedFirst < 1 || result.npcExcludedLast < result.npcExcludedFirst ||
        result.npcExcludedLast >= result.npcMonsterCount || result.rewardMultiplier < 1 || result.nativeAward < 1 ||
        result.firstTownHall < 1 || result.progressRandomRange < 1)
        throw Exception("MM8 native bounty operands are outside their supported domains");
    return result;
}

const BountyRules &bountyRules() {
    static const auto result = decodeBountyRules(executable());
    return result;
}

Time nextBountyMonth(Time now) {
    constexpr int64_t month = Duration::fromMonths(1).ticks();
    if (now.ticks() < 0 || now.ticks() > std::numeric_limits<int64_t>::max() - month)
        throw Exception("MM8 bounty deadline cannot represent the next native month");
    return Time::fromTicks((now.ticks() / month + 1) * month);
}

MonsterId rollBountyTarget(const BountyRules &rules, RandomEngine &random, bool npc, int houseMonsterCount) {
    const int count = npc ? rules.npcMonsterCount : houseMonsterCount;
    if (count < 1 || count > UINT16_MAX || rules.npcExcludedFirst < 1 || rules.npcExcludedLast < rules.npcExcludedFirst ||
        (npc && rules.npcExcludedLast >= count))
        throw Exception("MM8 bounty target draw requires validated native candidates");
    int target;
    do {
        target = random.random(count) + 1;
    } while (npc && target >= rules.npcExcludedFirst && target <= rules.npcExcludedLast);
    return static_cast<MonsterId>(target);
}

} // namespace mm8
