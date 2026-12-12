#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

namespace mm8 {
/** Recognized original data only. Unknown, modified and already patched data remain byte-for-byte as supplied. */
std::optional<std::string> patchedDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                         bool juggernautRadius, bool trashPerception);
} // namespace mm8
