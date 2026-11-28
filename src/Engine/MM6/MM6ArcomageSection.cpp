#include "MM6ArcomageSection.h"

#include <array>
#include <stdexcept>

namespace mm6 {

static constexpr std::array<char, 4> ARCO = {'A', 'R', 'C', 'O'};

static void validate(ArcomageProgress progress, GameTitle title) {
    if (title != GameTitle::MM6 || (progress.wins & ~arcomageChampionshipMask))
        throw std::runtime_error("Invalid MM6 Arcomage championship owner");
}

std::optional<SaveSection> encodeArcomageSection(const ArcomageProgress &progress, GameTitle title) {
    validate(progress, title);
    if (!progress.wins && !progress.ringClaimed)
        return std::nullopt;
    SaveSection section{ARCO, false, {1}};
    for (int shift = 0; shift < 32; shift += 8)
        section.payload.push_back((progress.wins >> shift) & 0xff);
    section.payload.push_back(progress.ringClaimed);
    return section;
}

ArcomageProgress decodeArcomageSection(const SaveContainer &container, GameTitle title) {
    validate({}, title);
    const SaveSection *found = nullptr;
    for (const SaveSection &section : container.sections) {
        if (section.tag != ARCO)
            continue;
        if (found)
            throw std::runtime_error("Duplicate MM6 ARCO section");
        found = &section;
    }
    if (!found)
        return {};
    const auto &bytes = found->payload;
    if (found->required || bytes.size() != 6 || bytes[0] != 1 || bytes[5] > 1)
        throw std::runtime_error("Malformed MM6 ARCO section");
    ArcomageProgress progress;
    for (int index = 0; index < 4; ++index)
        progress.wins |= std::uint32_t(bytes[index + 1]) << (8 * index);
    progress.ringClaimed = bytes[5];
    validate(progress, title);
    return progress;
}

} // namespace mm6
