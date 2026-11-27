#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/ItemEnums.h"

#include "Utility/IndexedArray.h"

class Blob;

namespace mm8 {

inline constexpr int kRosterSize = 50;
inline constexpr int kSpellSchoolCount = 12;

/**
 * An item a roster character starts with.
 */
struct RosterItem {
    int item = 0; // MM8's own item number, from 1 to 999. Not checked against the item table.
    ItemTreasureLevel treasureLevel = ITEM_TREASURE_LEVEL_1; // MM8 rolls the item's enchantment at this level.
};

/**
 * A character of MM8's roster, as `roster.txt` describes it and MM8-Rel.exe loads it into the party's 50-character
 * array at new game. Record `n` of the table is roster index `n`.
 */
struct RosterCharacter {
    std::string name;
    Class classType = CLASS_MM8_NECROMANCER;
    int birthYear = 0;
    int picture = 0;
    int voice = 0;
    int64_t experience = 0;
    int level = 1;
    IndexedArray<int, ATTRIBUTE_FIRST_STAT, ATTRIBUTE_LAST_STAT> stats = {};
    IndexedArray<int, ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_BODY> resistances = {};
    int skillPoints = 0;
    IndexedArray<CombinedSkillValue, SKILL_FIRST, SKILL_LAST_MM8> skills = {}; // Skills MM8 doesn't have stay empty.
    std::array<int, kSpellSchoolCount> spellCounts = {}; // School `n` is MM8 skill `12 + n`. A count of `k` is its first `k` spells.
    int questBit = 0; // MM8 sets it when the character leaves the party.
    std::vector<RosterItem> items; // MM8 equips those the character has the skill for and puts the rest in the backpack.
    std::string biography;
};

/**
 * Parses `roster.txt`, MM8's table of the 50 characters a party can hold. Values are taken as MM8-Rel.exe takes
 * them: a class name it doesn't know is a Necromancer, a mastery other than "E", "M" or "G" is novice, a birth year
 * is capped at 1156, a level is at least 1 and a spell count at most 11. Records past the 50th are not read.
 *
 * @param roster                        Contents of `roster.txt`.
 * @return                              The 50 roster characters, by roster index.
 * @throws Exception                    When the table has fewer than 50 records, a record is numbered out of order or
 *                                      is too short, or a cell holds a value MM8 can't represent.
 */
std::vector<RosterCharacter> parseRoster(const Blob &roster);

} // namespace mm8
