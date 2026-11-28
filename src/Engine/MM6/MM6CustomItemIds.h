#pragma once

#include <cstdint>

namespace mm6 {

inline constexpr std::uint32_t importedWarlordItemId = 581;

constexpr bool isNativeOrCustomItemId(std::uint32_t id) {
    return (id >= 1 && id <= 580) || id == importedWarlordItemId;
}

} // namespace mm6
