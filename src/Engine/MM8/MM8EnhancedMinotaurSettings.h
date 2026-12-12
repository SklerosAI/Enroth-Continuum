#pragma once

#include "Engine/MM8/MM8EnhancedMinotaur.h"

namespace mm8 {

/** Default for unbound native Minotaurs. Existing registered paths remain character-owned state. */
EnhancedMinotaurPath enhancedMinotaurDefaultPath(const char *value);
/** Read once at resource construction. Detached restore consumes the frozen selection. */
EnhancedMinotaurPath enhancedMinotaurDefaultPath();

} // namespace mm8
