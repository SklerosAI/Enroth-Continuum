#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "Engine/GameTitle.h"

namespace mm8 {
/** Registers an explicitly selected native MM8 profile before config/save writes. Other titles and RAM clear it. */
void setStartupSessionProfile(GameTitle title, bool ramUserData, const std::filesystem::path &path,
    const std::filesystem::path &gameDataRoot = {});
/** Revalidates the directory and title marker. No authority to bypass the atomic save slot's path checks. */
std::optional<std::filesystem::path> startupSessionProfile();

std::string startupSessionProfileRefusal();
} // namespace mm8
