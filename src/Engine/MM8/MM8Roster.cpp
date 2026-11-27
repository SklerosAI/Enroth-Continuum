#include "MM8Roster.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

namespace mm8 {

static constexpr int kFirstRecordLine = 2; // Below a title line and a header row.
static constexpr int kCellCount = 124; // MM8 reads up to the biography. A trailing end marker is ignored.
static constexpr int kFirstQuestBit = 400;
static constexpr int kMaxNameLength = 31;
static constexpr int kMaxBiographyLength = 649;
static constexpr int kMaxBirthYear = 1156;
static constexpr int kMaxSpellCount = 11;

static constexpr int kNameColumn = 1;
static constexpr int kClassColumn = 2;
static constexpr int kBirthYearColumn = 3;
static constexpr int kPictureColumn = 4;
static constexpr int kVoiceColumn = 5;
static constexpr int kExperienceColumn = 6;
static constexpr int kLevelColumn = 7;
static constexpr int kFirstStatColumn = 8;
static constexpr int kFirstResistanceColumn = 15;
static constexpr int kSkillPointsColumn = 21;
static constexpr int kFirstSkillColumn = 22; // Mastery letter, then level, for each of MM8's 39 skills.
static constexpr int kFirstSpellColumn = 100;
static constexpr int kQuestBitColumn = 112;
static constexpr int kFirstItemColumn = 113;
static constexpr int kItemColumnCount = 10;
static constexpr int kBiographyColumn = 123;

// Stat columns are in the order of MM8's character record, which puts Speed before Accuracy.
static constexpr std::array<Attribute, 7> kStatColumns = {
    ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE, ATTRIBUTE_SPEED, ATTRIBUTE_ACCURACY,
    ATTRIBUTE_LUCK,
};

// MM8-Rel.exe matches class names case-insensitively.
static constexpr std::array<std::pair<std::string_view, int>, 19> kClassNames = {{
    {"necromancer", 0}, {"necromancer2", 1}, {"lich", 1}, {"cleric", 2}, {"cleric2", 3}, {"priestofsun", 3},
    {"knight", 4}, {"knight2", 5}, {"champion", 5}, {"troll", 6}, {"troll2", 7}, {"minotaur", 8}, {"minotaur2", 9},
    {"darkelf", 10}, {"darkelf2", 11}, {"vampire", 12}, {"vampire2", 13}, {"dragon", 14}, {"dragon2", 15},
}};

template<class T>
static T parseNumber(const std::vector<std::string> &cells, int record, int column) {
    std::string_view text = trim(cells[column]);
    if (text.empty())
        return 0; // MM8 reads a blank cell as 0.
    T result = 0;
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error != std::errc() || end != text.data() + text.size())
        throw Exception("roster.txt record {} has '{}' in column {}, where a number is expected", record, cells[column], column);
    return result;
}

static Class parseClass(std::string_view name) {
    for (const auto &[knownName, nativeClass] : kClassNames)
        if (ascii::noCaseEquals(name, knownName))
            return *engineClass(nativeClass);
    return *engineClass(0);
}

static Mastery parseMastery(std::string_view letter) {
    if (ascii::noCaseEquals(letter, "G"))
        return MASTERY_GRANDMASTER;
    if (ascii::noCaseEquals(letter, "M"))
        return MASTERY_MASTER;
    if (ascii::noCaseEquals(letter, "E"))
        return MASTERY_EXPERT;
    return MASTERY_NOVICE;
}

static RosterCharacter parseRecord(const std::vector<std::string> &cells, int record) {
    if (std::cmp_less(cells.size(), kCellCount))
        throw Exception("roster.txt record {} has {} cells, expected at least {}", record, cells.size(), kCellCount);
    if (parseNumber<int>(cells, record, 0) != record)
        throw Exception("roster.txt record {} is numbered '{}'", record, cells[0]);

    RosterCharacter result;
    result.name = cells[kNameColumn].substr(0, kMaxNameLength);
    result.classType = parseClass(cells[kClassColumn]);
    result.birthYear = std::min(parseNumber<int>(cells, record, kBirthYearColumn), kMaxBirthYear);
    result.picture = parseNumber<int>(cells, record, kPictureColumn);
    result.voice = parseNumber<int>(cells, record, kVoiceColumn);
    result.experience = parseNumber<int64_t>(cells, record, kExperienceColumn);
    result.level = std::max(parseNumber<int>(cells, record, kLevelColumn), 1);
    for (int i = 0; i < static_cast<int>(kStatColumns.size()); i++)
        result.stats[kStatColumns[i]] = parseNumber<int>(cells, record, kFirstStatColumn + i);
    for (int i = 0; i < static_cast<int>(result.resistances.size()); i++)
        result.resistances[static_cast<Attribute>(std::to_underlying(ATTRIBUTE_RESIST_FIRE) + i)] =
            parseNumber<int>(cells, record, kFirstResistanceColumn + i);
    result.skillPoints = parseNumber<int>(cells, record, kSkillPointsColumn);

    for (int native = 0; native < kSkillCount; native++) {
        const int column = kFirstSkillColumn + 2 * native;
        const int level = parseNumber<int>(cells, record, column + 1);
        const Mastery mastery = parseMastery(cells[column]);
        if (level == 0 && mastery == MASTERY_NOVICE)
            continue;
        if (!CombinedSkillValue::isValid(level, mastery))
            throw Exception("roster.txt record {} has skill '{}' at level {} in column {}", record, cells[column], level, column);
        result.skills[*engineSkill(native)] = CombinedSkillValue(level, mastery);
    }

    for (int school = 0; school < kSpellSchoolCount; school++)
        result.spellCounts[school] = std::clamp(parseNumber<int>(cells, record, kFirstSpellColumn + school), 0, kMaxSpellCount);

    result.questBit = parseNumber<int>(cells, record, kQuestBitColumn);
    if (result.questBit != kFirstQuestBit + record)
        throw Exception("roster.txt record {} has quest bit {}, MM8 uses {}", record, result.questBit, kFirstQuestBit + record);

    for (int column = kFirstItemColumn; column < kFirstItemColumn + kItemColumnCount; column++) {
        const int value = parseNumber<int>(cells, record, column);
        const int treasureLevel = std::max(value / 1000, 1);
        if (value < 0 || treasureLevel > std::to_underlying(ITEM_TREASURE_LEVEL_LAST_RANDOM))
            throw Exception("roster.txt record {} has item {} in column {}", record, value, column);
        if (value % 1000 != 0)
            result.items.push_back({value % 1000, static_cast<ItemTreasureLevel>(treasureLevel)});
    }

    result.biography = cells[kBiographyColumn].substr(0, kMaxBiographyLength);
    return result;
}

std::vector<RosterCharacter> parseRoster(const Blob &roster) {
    std::vector<std::string_view> lines = split(roster.str()).by("\r\n");
    if (std::cmp_less(lines.size(), kFirstRecordLine + kRosterSize))
        throw Exception("roster.txt has {} lines, expected at least {}", lines.size(), kFirstRecordLine + kRosterSize);

    std::vector<RosterCharacter> result;
    result.reserve(kRosterSize);
    for (int record = 0; record < kRosterSize; record++) {
        std::vector<std::string> cells;
        for (std::string_view cell : split(lines[kFirstRecordLine + record]).by('\t'))
            cells.push_back(unquote(cell));
        result.push_back(parseRecord(cells, record));
    }
    return result;
}

} // namespace mm8
