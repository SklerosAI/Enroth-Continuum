#include "MM8WeaponSlaying.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

static int monsterComparison(const Executable &exe, uint32_t address) {
    if (exe.u8(address) == 0x83 && exe.u8(address + 1) == 0xFE)
        return exe.i8(address + 2);
    if (exe.u8(address) == 0x81 && exe.u8(address + 1) == 0xFE)
        return exe.i32(address + 2);
    throw Exception("MM8 weapon slaying has no checked comparison at0x{:X}", address);
}

static int enchantmentComparison(const Executable &exe, uint32_t address) {
    if (exe.u8(address) != 0x83 || exe.u8(address + 1) != 0xF8)
        throw Exception("MM8 weapon slaying has no checked enchantment at0x{:X}", address);
    const int value = exe.i8(address + 2);
    if (value <= 0)
        throw Exception("MM8 weapon slaying enchantment must be positive");
    return value;
}

WeaponSlayingRules decodeWeaponSlayingRules(const Executable &exe) {
    WeaponSlayingRules result;
    constexpr std::array<int, 4> kinds = {1, 7, 2, 8};
    constexpr std::array<uint32_t, 4> targets = {0x437174, 0x43711D, 0x4370C2, 0x4371AD};
    constexpr std::array<std::array<uint32_t, 3>, 4> enchantments = {{{0x48E3D1, 0x48E4EA, 0x48E73F},
        {0x48E3E6, 0x48E4FF, 0x48E754}, {0x48E3F6, 0x48E50D, 0x48E761}, {0x48E403, 0x48E516, 0x48E76A}}};
    const std::array<std::vector<std::pair<uint32_t, uint32_t>>, 4> comparisons = {{
        {{0x437174, 0x437179}, {0x437182, 0x43718A}, {0x437196, 0x4371A2}},
        {{0x43711D, 0x437122}, {0x43712B, 0x437130}, {0x437139, 0x43713E},
         {0x437147, 0x43714C}, {0x437155, 0x43715A}, {0x437163, 0x43716C}},
        {{0x4370C2, 0x4370C7}, {0x4370D0, 0x4370D8}, {0x4370E4, 0x4370EC},
         {0x4370F8, 0x4370FD}, {0x437106, 0x437112}},
        {{0x4371AD, 0x4371B2}, {0x4371BB, 0x4371C0}, {0x4371C5, 0x4371CA}, {0x4371CF, 0x4371D4},
         {0x4371D9, 0x4371E1}, {0x4371E9, 0x4371F1}, {0x4371F9, 0x4371FE},
         {0x437203, 0x437208}, {0x437210, 0x437215}}
    }};
    for (size_t i = 0; i < result.branches.size(); ++i) {
        if (exe.u32(0x43724D + 4 * (kinds[i] - 1)) != targets[i])
            throw Exception("MM8 weapon slaying classifier dispatch differs");
        auto &branch = result.branches[i];
        branch.enchantment = enchantmentComparison(exe, enchantments[i][0]);
        for (uint32_t address : enchantments[i])
            if (enchantmentComparison(exe, address) != branch.enchantment)
                throw Exception("MM8 melee and ranged slaying enchantments disagree");
        for (auto [lowAddress, highAddress] : comparisons[i]) {
            const int low = monsterComparison(exe, lowAddress);
            const int high = monsterComparison(exe, highAddress);
            if (low < 1 || high < low || high > INT16_MAX)
                throw Exception("MM8 weapon slaying classifier bounds differ");
            branch.monsterRanges.emplace_back(low, high);
        }
    }
    if (exe.u8(0x48E3EE) != 0x81 || exe.u8(0x48E3EF) != 0xFA ||
        exe.u8(0x48E3FB) != 0x81 || exe.u8(0x48E3FC) != 0xFA ||
        exe.u8(0x48E504) != 0x81 || exe.u8(0x48E505) != 0x7D || exe.u8(0x48E506) != 0 ||
        exe.u8(0x48E759) != 0x81 || exe.u8(0x48E75A) != 0x3F)
        throw Exception("MM8 weapon slaying artifact comparisons differ");
    result.branches[1].mainHandArtifact = exe.i32(0x48E3F0);
    result.branches[1].otherArtifact = exe.i32(0x48E507);
    result.branches[2].mainHandArtifact = exe.i32(0x48E3FD);
    if (result.branches[1].mainHandArtifact <= 0 || result.branches[2].mainHandArtifact <= 0 ||
        result.branches[1].otherArtifact != result.branches[1].mainHandArtifact ||
        exe.i32(0x48E75B) != result.branches[1].otherArtifact)
        throw Exception("MM8 weapon slaying artifact operands disagree");
    return result;
}

const WeaponSlayingRules &weaponSlayingRules() {
    static const auto result = decodeWeaponSlayingRules(executable());
    return result;
}

bool weaponSlays(const WeaponSlayingRules &rules, int item, int enchantment, int monster, bool mainHand) {
    if (monster <= 0)
        return false;
    for (const auto &branch : rules.branches) {
        const int artifact = mainHand ? branch.mainHandArtifact : branch.otherArtifact;
        if (enchantment == branch.enchantment || (artifact > 0 && item == artifact)) {
            return std::ranges::any_of(branch.monsterRanges, [monster](auto range) {
                return monster >= range.first && monster <= range.second;
            });
        }
    }
    return false;
}

} // namespace mm8
