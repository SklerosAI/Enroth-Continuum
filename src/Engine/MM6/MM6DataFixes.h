#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

namespace mm6 {

/**
 * @param gameTitle                     Title whose event data is being read.
 * @param filename                      Case-insensitive resource filename, without a directory.
 * @param original                      Decompressed resource data supplied by the owner.
 * @param enabled                       Whether the MM6 data-fix policy is enabled.
 * @return                              Patched data for an exact recognized original, otherwise empty.
 */
std::optional<std::string> patchedDataFile(GameTitle gameTitle, std::string_view filename, std::string_view original, bool enabled);

} // namespace mm6
