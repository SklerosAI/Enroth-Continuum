#include "MM8ArenaRules.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Executable.h"

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

namespace mm8 {

static int tierIndex(ArenaLevel tier) {
    const int index = std::to_underlying(tier) - 1;
    if (index < 0 || index >= 4)
        throw Exception("MM8 Arena needs one of its four native tiers");
    return index;
}

static int comparison(const Executable &exe, uint32_t address) {
    if (exe.u8(address) == 0x83 && exe.u8(address + 1) == 0xFE)
        return static_cast<int8_t>(exe.u8(address + 2));
    if (exe.u8(address) == 0x81 && exe.u8(address + 1) == 0xFE)
        return exe.i32(address + 2);
    throw Exception("MM8 Arena classifier has no checked comparison at0x{:X}", address);
}

ArenaRules decodeArenaRules(const Executable &exe) {
    ArenaRules result;
    // Native4BCAC0..4BCB09 walks the entire original MonsterInfo bank, not MM7's enum catalog.
    const uint32_t first = exe.u32(0x4BCAC3);
    const uint32_t last = exe.u32(0x4BCB05);
    const unsigned stride = exe.u8(0x4BCAFE);
    if (!stride || last < first || (last - first) % stride || (last - first) / stride >= UINT16_MAX)
        throw Exception("MM8 Arena native monster iteration is malformed");
    const size_t count = (last - first) / stride + 1;
    result.excludedMonsters.resize(count + 1);
    // Type6 calls types4,3,5. Decode their comparison operands instead of copying a native monster inventory.
    if (exe.u32(0x43724D + 5 * 4) != 0x436FF2 || exe.u32(0x43724D + 3 * 4) != 0x4370AB ||
        exe.u32(0x43724D + 2 * 4) != 0x43721A || exe.u32(0x43724D + 4 * 4) != 0x43702D)
        throw Exception("MM8 Arena native classifier dispatch differs");
    for (auto [address, kind] : std::array<std::pair<uint32_t, int>, 3>{{{0x436FF2, 4}, {0x437004, 3}, {0x437016, 5}}})
        if (exe.u8(address) != 0x6A || exe.u8(address + 1) != kind)
            throw Exception("MM8 Arena native classifier union differs");
    for (uint32_t address : {0x436FF7u, 0x437009u, 0x43701Bu})
        if (exe.u8(address) != 0xE8 || static_cast<int64_t>(address) + 5 + exe.i32(address + 1) != 0x436FDC)
            throw Exception("MM8 Arena native classifier call differs");
    const std::array<std::pair<uint32_t, uint32_t>, 11> ranges = {{
        {0x4370AB, 0x4370B7}, {0x43721A, 0x437222}, {0x43722A, 0x43722F}, {0x437234, 0x43723C},
        {0x43703D, 0x437042}, {0x43704B, 0x437050}, {0x437059, 0x43705E}, {0x437067, 0x43706C},
        {0x437075, 0x43707A}, {0x437083, 0x437088}, {0x437091, 0x43709D}
    }};
    auto exclude = [&](int low, int high) {
        if (low < 1 || high < low || static_cast<size_t>(high) > count)
            throw Exception("MM8 Arena exclusion exceeds its native monster bank");
        for (int id = low; id <= high; ++id)
            result.excludedMonsters[id] = true;
    };
    if (exe.u8(0x43702D) != 0x6A)
        throw Exception("MM8 Arena first classifier bound differs");
    exclude(exe.u8(0x43702E), comparison(exe, 0x437034));
    for (auto [low, high] : ranges)
        exclude(comparison(exe, low), comparison(exe, high));
    const int z = exe.i32(0x4BCBB2);
    for (size_t i = 0; i < result.placements.size(); ++i)
        result.placements[i] = {exe.i32(0x503138 + i * 8), exe.i32(0x50313C + i * 8), z};
    result.rewardMultipliers = {exe.u8(0x4BCB95), exe.u8(0x4BCB83), exe.i32(0x4BCB6E), exe.i32(0x4BCB5C)};
    result.countMinimum = {exe.u8(0x4BCB98), exe.u8(0x4BCB86), exe.u8(0x4BCB74), exe.u8(0x4BCB59)};
    result.countRandomRange = {exe.u8(0x4BCB8F), exe.u8(0x4BCB7D), exe.u8(0x4BCB69), 0};
    result.minimumLevel = exe.u8(0x4BCAA4);
    result.maximumLevel = exe.u8(0x4BCA93);
    result.sampledKinds = exe.u8(0x4BCB0F);
    result.actorLimit = exe.i32(0x4BC61D);
    if (result.minimumLevel < 1 || result.maximumLevel < result.minimumLevel || result.maximumLevel > UINT8_MAX ||
        result.sampledKinds < 1 || result.sampledKinds > 6 || result.actorLimit < 20 || result.actorLimit > 8192)
        throw Exception("MM8 Arena native iteration limits differ");
    for (int i = 0; i < 4; ++i)
        if (result.rewardMultipliers[i] < 0 || result.countMinimum[i] < 1 || result.countRandomRange[i] < 0 ||
            result.countMinimum[i] + std::max(0, result.countRandomRange[i] - 1) > 20)
            throw Exception("MM8 Arena tier operands exceed the prepared fight capacity");
    return result;
}

const ArenaRules &arenaRules() {
    static const auto result = decodeArenaRules(executable());
    return result;
}

ArenaFightPreparation prepareArenaFight(const ArenaRules &rules, ArenaLevel tier, int maximumOccupiedLevel,
                                        std::span<const ArenaMonsterBinding> monsters) {
    const int index = tierIndex(tier);
    if (maximumOccupiedLevel < 0 || rules.excludedMonsters.size() < 2 || rules.sampledKinds < 1 || rules.sampledKinds > 6 ||
        rules.minimumLevel < 1 || rules.maximumLevel < rules.minimumLevel || rules.rewardMultipliers[index] < 0 ||
        rules.countMinimum[index] < 1 || rules.countRandomRange[index] < 0 ||
        rules.countMinimum[index] + std::max(0, rules.countRandomRange[index] - 1) > 20)
        throw Exception("MM8 Arena has invalid progression or prepared rules");
    const uint32_t reward = static_cast<uint32_t>(maximumOccupiedLevel) * static_cast<uint32_t>(rules.rewardMultipliers[index]);
    const int lower = std::clamp(maximumOccupiedLevel / (tier == ARENA_LEVEL_LORD ? 1 : 2), rules.minimumLevel, rules.maximumLevel);
    const int64_t numerator = int64_t{maximumOccupiedLevel} * (tier == ARENA_LEVEL_PAGE ? 2 : tier == ARENA_LEVEL_SQUIRE ? 3 : 4);
    const int upper = static_cast<int>(std::clamp(numerator / 2, int64_t{rules.minimumLevel}, int64_t{rules.maximumLevel}));
    ArenaFightPreparation result{tier, reward, rules.countMinimum[index], rules.countRandomRange[index], rules.sampledKinds, {}};
    result.candidates.reserve(monsters.size());
    std::vector<bool> seen(rules.excludedMonsters.size());
    for (const auto &monster : monsters) {
        const int id = std::to_underlying(monster.id);
        if (id <= 0 || static_cast<size_t>(id) >= seen.size() || seen[id] || monster.level < 0 || monster.level > UINT8_MAX || monster.aiType < 0 || monster.aiType > 3)
            throw Exception("MM8 Arena needs unique native monster definitions");
        seen[id] = true;
        if (monster.aiType != 1 && !rules.excludedMonsters[id] && monster.level >= lower && monster.level <= upper)
            result.candidates.push_back(monster.id);
    }
    if (std::ranges::find(seen.begin() + 1, seen.end(), false) != seen.end())
        throw Exception("MM8 Arena monster definition bank is incomplete");
    if (result.candidates.empty())
        throw Exception("MM8 Arena has no native candidates for this party level"); // Native divides by zero here.
    std::ranges::sort(result.candidates, {}, [](MonsterId id) { return std::to_underlying(id); });
    return result;
}

ArenaFightPlan rollArenaFight(const ArenaFightPreparation &preparation, RandomEngine &random) {
    if (preparation.candidates.empty() || preparation.candidates.size() > INT_MAX || preparation.sampledKinds < 1 || preparation.sampledKinds > 6 ||
        preparation.countMinimum < 1 || preparation.countRandomRange < 0 || preparation.countMinimum + std::max(0, preparation.countRandomRange - 1) > 20)
        throw Exception("MM8 Arena fight was not prepared before drawing randomness");
    auto draw = [&](int bound) {
        const int result = random.random(bound);
        if (result < 0 || result >= bound)
            throw Exception("MM8 Arena random endpoint returned an invalid choice");
        return result;
    };
    std::array<MonsterId, 6> selected;
    const int kinds = std::min(preparation.sampledKinds, static_cast<int>(preparation.candidates.size()));
    for (int i = 0; i < kinds; ++i)
        selected[i] = preparation.candidates[draw(preparation.candidates.size())];
    ArenaFightPlan result;
    result.count = preparation.countMinimum + (preparation.countRandomRange ? draw(preparation.countRandomRange) : 0);
    result.reward = preparation.reward;
    for (int i = 0; i < result.count; ++i)
        result.monsters[i] = selected[draw(kinds)];
    return result;
}

ArenaReward prepareArenaReward(ArenaLevel tier, uint32_t prize, uint32_t carriedGold, uint8_t wins) {
    const int index = tierIndex(tier);
    return {carriedGold + prize, static_cast<uint8_t>(wins + 1), 46 + index};
}

} // namespace mm8
