#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "Engine/ArenaEnums.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/GameTitle.h"
#include "MM6SaveContainer.h"

namespace mm6 {

using ArenaWins = std::array<std::uint8_t, 4>;

constexpr bool isArenaAward(AwardId award) {
    return std::to_underlying(award) >= 84 && std::to_underlying(award) <= 87;
}

constexpr AwardId arenaAwardForLevel(ArenaLevel level) {
    return static_cast<AwardId>(83 + std::to_underlying(level));
}

/**
 * @offset 0x4A37C0
 *
 * @param level                         Selected Arena difficulty.
 * @param characterLevel                Highest actual party level.
 * @return                              Minimum opponent level. Lord uses the full party level, the other ranks half.
 */
constexpr int arenaMinimumLevel(ArenaLevel level, int characterLevel) {
    return level == ARENA_LEVEL_LORD ? characterLevel : characterLevel / 2;
}

/**
 * @param wins                          Completed fights by difficulty, Page through Lord.
 * @param title                         Only MM6 is accepted.
 * @return                              Optional ARNA owner, omitted until at least one counter is nonzero.
 */
std::optional<SaveSection> encodeArenaSection(const ArenaWins &wins, GameTitle title);

/**
 * @param container                     EC6 session container. Older saves omit ARNA and start with zero counters.
 * @param title                         Only MM6 is accepted.
 * @return                              Validated native byte counters. Duplicate or malformed owners throw.
 */
ArenaWins decodeArenaSection(const SaveContainer &container, GameTitle title);

} // namespace mm6
