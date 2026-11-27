#include "HostilityTable.h"

#include <string>

#include "Library/Serialization/Serialization.h"

#include "Utility/Memory/Blob.h"
#include "Utility/Segment.h"
#include "Utility/String/Split.h"

HostilityTable *pHostilityTable;

void HostilityTable::InitializeMm6() {
    // MM6 has no hostile.txt. Party hostility comes from monsters.txt; until
    // faction behavior is mapped, keep monster-to-monster relations friendly.
    for (auto &line : relations)
        line.fill(HOSTILITY_FRIENDLY);
}

//----- (004547E4) --------------------------------------------------------
void HostilityTable::Initialize(const Blob &factions) {
    // hostile.txt table structure: monster name (localized, not used) | hostility values per monster group...
    for (auto &line : relations)
        line.fill(HOSTILITY_FRIENDLY);

    // MM8's table covers 67 monster types and pads its rows and its end with empty cells.
    for (auto [line, row] : split(factions.str()).by("\r\n").drop(1).skip("").zip(Segment(0, 88))) {
        for (auto [cell, col] : split(line).by('\t').drop(1).zip(Segment(0, 88))) {
            if (cell.empty())
                break;
            relations[static_cast<MonsterType>(col)][static_cast<MonsterType>(row)] = static_cast<MonsterHostility>(fromString<int>(cell));
        }
    }
}
