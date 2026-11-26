#include "MM6SaveThumbnailSection.h"

#include <array>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mm6 {
namespace {

constexpr std::array<char, 4> thumbnailTag = {'T', 'H', 'M', 'B'};

std::span<const std::uint8_t> checkedThumbnail(const SaveContainer &container, GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("MM6 thumbnail needs the MM6 title");
    const SaveSection *thumbnail = nullptr;
    for (const SaveSection &section : container.sections) {
        if (section.tag != thumbnailTag)
            continue;
        if (thumbnail)
            throw std::runtime_error("MM6 save has duplicate thumbnails");
        thumbnail = &section;
    }
    if (!thumbnail)
        return {};
    if (thumbnail->required || thumbnail != &container.sections.back() || thumbnail->payload.size() != SAVE_THUMBNAIL_BYTES)
        throw std::runtime_error("MM6 thumbnail is not an optional final 150 by 112 RGBA image");
    return thumbnail->payload;
}

} // namespace

std::optional<SaveSection> encodeSaveThumbnailSection(std::span<const std::uint8_t> rgba, GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("MM6 thumbnail needs the MM6 title");
    if (rgba.empty())
        return std::nullopt;
    if (rgba.size() != SAVE_THUMBNAIL_BYTES)
        throw std::runtime_error("MM6 thumbnail has the wrong byte count");
    return SaveSection{thumbnailTag, false, {rgba.begin(), rgba.end()}};
}

std::vector<std::uint8_t> decodeSaveThumbnailSection(const SaveContainer &container, GameTitle title) {
    const std::span<const std::uint8_t> pixels = checkedThumbnail(container, title);
    return {pixels.begin(), pixels.end()};
}

void removeSaveThumbnailSection(SaveContainer *container, GameTitle title) {
    if (!checkedThumbnail(*container, title).empty())
        container->sections.pop_back();
}

std::vector<std::uint8_t> withSaveThumbnail(std::span<const std::uint8_t> candidate,
                                         std::span<const std::uint8_t> rgba, GameTitle title) {
    auto thumbnail = encodeSaveThumbnailSection(rgba, title);
    if (!thumbnail)
        return {candidate.begin(), candidate.end()};
    SaveContainer container = decodeSaveContainer(candidate);
    if (container.version != 5 && container.version != 7)
        throw std::runtime_error("MM6 thumbnail only decorates v5 and v7 saves");
    removeSaveThumbnailSection(&container, title);
    container.sections.push_back(std::move(*thumbnail));
    return encodeSaveContainer(container);
}

} // namespace mm6
