#pragma once

#include <array>

namespace mm8 {

class Executable;

inline constexpr int kClassCount = 16;
inline constexpr int kClassFamilyCount = 8;
inline constexpr int kSkillCount = 39;
inline constexpr int kStatCount = 7;

enum class ManaAttribute { Intellect, Personality, None };

/**
 * How one stat starts at character creation.
 */
struct StartingStat {
    int base = 0;
    int max = 0;
    int cost = 0; // Creation points spent per raise.
    int gain = 0; // Stat points one raise adds.
};

/**
 * MM8 class rules from `MM8-Rel.exe`. Classes, skills and stats are indexed by MM8's own numbers, which are not the
 * engine's `Class` and `Skill` values. Class `2n` and its promotion `2n + 1` form family `n`. Stats are ordered Might,
 * Intellect, Personality, Endurance, Accuracy, Speed, Luck.
 */
struct ClassRules {
    std::array<int, kClassCount> hpBase = {};
    std::array<int, kClassCount> spBase = {};
    std::array<int, kClassCount> hpPerLevel = {};
    std::array<int, kClassCount> spPerLevel = {};
    std::array<ManaAttribute, kClassCount> manaAttribute = {};
    std::array<std::array<StartingStat, kStatCount>, kClassCount> startingStats = {};
    std::array<std::array<int, kSkillCount>, kClassFamilyCount> startingSkills = {}; // 0 unavailable, 1 choosable, 2 given.
    std::array<std::array<int, kSkillCount>, kClassCount> masteryCaps = {}; // 0 unavailable, 1 novice up to 4 grandmaster.
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The class rules it holds.
 * @throws Exception                    When a starting skill or mastery value is out of range.
 */
ClassRules decodeClassRules(const Executable &exe);

/** Original MM8 rules, decoded from the validated executable on first use. */
const ClassRules &classRules();

} // namespace mm8
