#pragma once

#include <cstdint>
#include <optional>

#include "Engine/GameTitle.h"
#include "MM6SaveContainer.h"

namespace mm6 {

inline constexpr int firstArcomageTavern = 92;
inline constexpr int lastArcomageTavern = 112;
inline constexpr std::uint32_t arcomageChampionshipMask = (1u << 21) - 1;

constexpr bool isArcomageTavern(int house) {
    return house >= firstArcomageTavern && house <= lastArcomageTavern;
}

struct ArcomageProgress {
    std::uint32_t wins = 0;
    bool ringClaimed = false;
    auto operator<=>(const ArcomageProgress &) const = default;
};

constexpr bool isArcomageChampion(std::uint32_t wins) {
    return wins == arcomageChampionshipMask;
}

std::optional<SaveSection> encodeArcomageSection(const ArcomageProgress &progress, GameTitle title);
ArcomageProgress decodeArcomageSection(const SaveContainer &container, GameTitle title);

} // namespace mm6
