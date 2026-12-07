#include "MM6Arena.h"

#include <algorithm>
#include <stdexcept>

namespace mm6 {
namespace {

constexpr std::array<char, 4> arenaTag = {'A', 'R', 'N', 'A'};

void requireMM6(GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("Arena counter owner requires MM6");
}

} // namespace

std::optional<SaveSection> encodeArenaSection(const ArenaWins &wins, GameTitle title) {
    requireMM6(title);
    const bool noWins = std::ranges::all_of(wins, [](std::uint8_t value) { return value == 0; });
    if (noWins)
        return std::nullopt;
    SaveSection section{arenaTag, false, {1}};
    section.payload.insert(section.payload.end(), wins.begin(), wins.end());
    return section;
}

ArenaWins decodeArenaSection(const SaveContainer &container, GameTitle title) {
    requireMM6(title);
    const SaveSection *found = nullptr;
    for (const SaveSection &section : container.sections) {
        if (section.tag != arenaTag)
            continue;
        if (found)
            throw std::runtime_error("Duplicate MM6 ARNA section");
        found = &section;
    }
    if (!found)
        return {};
    if (found->required || found->payload.size() != 5 || found->payload[0] != 1)
        throw std::runtime_error("Malformed MM6 ARNA section");
    ArenaWins result;
    std::copy_n(found->payload.begin() + 1, result.size(), result.begin());
    return result;
}

} // namespace mm6
