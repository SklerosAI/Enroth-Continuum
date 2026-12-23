#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

namespace mm8 {
/**
 * Moves a fully read MM8 file with a malformed native envelope/header into the profile's `quarantined-saves` folder
 * with a notice, through `atomic_save::retainSaveFile`. Content/resource compatibility refusals and IO failures do not
 * authorize a move. No file is deleted.
 *
 * @param profile                       Canonical startup profile.
 * @param fileName                      One ordinary `.mm8` or `.mm8.bak` file in its saves folder.
 * @return                              Retained file path after a verified move, nothing when it is not malformed.
 */
std::optional<std::filesystem::path> quarantineMalformedSave(const std::filesystem::path &profile, std::string_view fileName);
} // namespace mm8
