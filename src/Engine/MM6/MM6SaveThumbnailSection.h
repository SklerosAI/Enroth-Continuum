#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Engine/GameTitle.h"

#include "MM6SaveContainer.h"

namespace mm6 {

inline constexpr int SAVE_THUMBNAIL_WIDTH = 150;
inline constexpr int SAVE_THUMBNAIL_HEIGHT = 112;
inline constexpr std::size_t SAVE_THUMBNAIL_BYTES = SAVE_THUMBNAIL_WIDTH * SAVE_THUMBNAIL_HEIGHT * 4;

std::optional<SaveSection> encodeSaveThumbnailSection(std::span<const std::uint8_t> rgba, GameTitle title);
std::vector<std::uint8_t> decodeSaveThumbnailSection(const SaveContainer &container, GameTitle title);
void removeSaveThumbnailSection(SaveContainer *container, GameTitle title);
std::vector<std::uint8_t> withSaveThumbnail(std::span<const std::uint8_t> candidate,
                                         std::span<const std::uint8_t> rgba, GameTitle title);

} // namespace mm6
