#include "MM6LastTownSection.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace mm6 {

static constexpr std::array<char, 4> LTWN = {'L', 'T', 'W', 'N'};
static constexpr std::uint8_t VERSION = 1;
static constexpr std::size_t MAX_NAME = 32;

static void requireMM6(GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("MM6 LTWN requires the MM6 title");
}

static bool isCanonicalOutdoorName(const std::string &name) {
    return name.size() > 4 && name.size() <= MAX_NAME && name.ends_with(".odm") &&
           std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.'; });
}

std::optional<SaveSection> encodeLastTownSection(const std::string &lastTownMap, GameTitle title) {
    requireMM6(title);
    if (lastTownMap.empty())
        return std::nullopt;
    if (!isCanonicalOutdoorName(lastTownMap))
        throw std::runtime_error("MM6 LTWN town is not a lower-case outdoor map name");
    SaveSection section{LTWN, false, {VERSION, static_cast<std::uint8_t>(lastTownMap.size())}};
    section.payload.insert(section.payload.end(), lastTownMap.begin(), lastTownMap.end());
    return section;
}

std::string decodeLastTownSection(const SaveContainer &container, GameTitle title) {
    requireMM6(title);
    const SaveSection *section = nullptr;
    for (const SaveSection &candidate : container.sections) {
        if (candidate.tag != LTWN)
            continue;
        if (section)
            throw std::runtime_error("duplicate MM6 LTWN section");
        section = &candidate;
    }
    if (!section)
        return {};

    const std::vector<std::uint8_t> &bytes = section->payload;
    if (section->required || bytes.size() < 2 || bytes[0] != VERSION || bytes.size() != 2u + bytes[1])
        throw std::runtime_error("malformed MM6 LTWN section");
    std::string result(bytes.begin() + 2, bytes.end());
    if (!isCanonicalOutdoorName(result))
        throw std::runtime_error("MM6 LTWN town is not a lower-case outdoor map name");
    return result;
}

} // namespace mm6
