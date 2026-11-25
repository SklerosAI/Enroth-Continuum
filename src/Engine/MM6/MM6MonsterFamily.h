#pragma once

#include <utility>

#include "Engine/Objects/MonsterEnums.h"

namespace mm6 {

/**
 * @offset 0x426F14
 *
 * @param monster                       MM6 monster ID, its row in `monsters.txt`.
 * @return                              Whether the monster is undead to Turn Undead and Mass Fear. These are the
 *                                      Ghost, Lich and Skeleton families, 73 to 75, 94 to 96 and 154 to 156.
 */
constexpr bool isUndead(MonsterId monster) {
    const int family = (std::to_underlying(monster) - 1) / 3;
    return family == 24 || family == 31 || family == 51;
}

} // namespace mm6
