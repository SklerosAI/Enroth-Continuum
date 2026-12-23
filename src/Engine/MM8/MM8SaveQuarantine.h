#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

namespace mm8 {
/**
 * Moves a fully read MM8 save into `quarantined-saves` if its native envelope or header is malformed.
 * Compatibility with the current game resources is checked separately.
 *
 * @param profile                       Canonical startup profile.
 * @param fileName                      One ordinary `.mm8` or `.mm8.bak` file in its saves folder.
 * @return                              Retained file path after a verified move. Empty if retention is refused.
 */
std::optional<std::filesystem::path> quarantineMalformedSave(const std::filesystem::path &profile, std::string_view fileName);
} // namespace mm8
