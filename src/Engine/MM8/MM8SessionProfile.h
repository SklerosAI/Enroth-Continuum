#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "Engine/GameTitle.h"

namespace mm8 {
/**
 * Registers an explicitly selected native MM8 profile before config/save writes. Other titles and RAM clear it.
 * Refusals are `Exception`s that name the profile endpoint and the platform error, never filesystem exceptions.
 */
void setStartupSessionProfile(GameTitle title, bool ramUserData, const std::filesystem::path &path,
    const std::filesystem::path &gameDataRoot = {});
/**
 * Revalidates the directory, title marker, configuration file, logs and saves folders. No authority to bypass the
 * atomic save slot's path checks. Unreadable endpoints return nothing instead of throwing.
 */
std::optional<std::filesystem::path> startupSessionProfile();

/**
 * @return                              Player-facing sentence naming the endpoint of the registered native profile
 *                                      that `startupSessionProfile()` refuses. Empty when the profile is usable or
 *                                      when no native profile was registered.
 */
std::string startupSessionProfileRefusal();
} // namespace mm8
