#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "Engine/Objects/CharacterEnums.h"

class Blob;
class RandomEngine;

namespace mm8 {

inline constexpr int kPcNameColumnCount = 8;

/**
 * MM8's random character names from `pcnames.txt`. Its columns are Knight and Cleric male, Knight and Cleric female,
 * Dark Elf male, Dark Elf female, Troll and Minotaur, Vampire and Necromancer female, Vampire and Necromancer male,
 * and Dragon.
 */
struct PcNames {
    std::array<std::vector<std::string>, kPcNameColumnCount> columns;

    /**
     * @param classType                 An MM8 class.
     * @param sex                       Sex of the character.
     * @return                          The names MM8-Rel.exe picks from for that class and sex.
     * @throws Exception                When `classType` isn't an MM8 class.
     */
    const std::vector<std::string> &names(Class classType, Sex sex) const;
};

/**
 * Parses `pcnames.txt`. Below a header row, each column lists names until a blank cell or "*end".
 *
 * @param pcNames                       Contents of `pcnames.txt`.
 * @return                              The names, by column.
 * @throws Exception                    When a column has no names or a row is too short for its columns.
 */
PcNames parsePcNames(const Blob &pcNames);

/**
 * Draws creation names from `pcnames.txt`. A column repeats a name only after all of its names were drawn, as in
 * MM8-Rel.exe.
 */
class PcNameDeck {
 public:
    explicit PcNameDeck(PcNames names);

    /**
     * @param classType                 An MM8 class.
     * @param sex                       Sex of the character.
     * @param rng                       Random engine that picks among the names not drawn yet.
     * @return                          A name from the column for that class and sex.
     * @throws Exception                When `classType` isn't an MM8 class.
     */
    const std::string &draw(Class classType, Sex sex, RandomEngine &rng);

 private:
    PcNames _names;
    std::array<std::vector<size_t>, kPcNameColumnCount> _undrawn;
};

} // namespace mm8
