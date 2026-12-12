#include "MM8EnhancedMinotaurSettings.h"

#include <cstdlib>
#include <string_view>

#include "Utility/Exception.h"

namespace mm8 {

EnhancedMinotaurPath enhancedMinotaurDefaultPath(const char *value) {
    if (!value || std::string_view(value) == "light")
        return EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT;
    if (std::string_view(value) == "dark")
        return EnhancedMinotaurPath::MINOTAUR_PATH_DARK;
    throw Exception("MM8 enhanced Minotaur default path must be light or dark");
}

EnhancedMinotaurPath enhancedMinotaurDefaultPath() {
    return enhancedMinotaurDefaultPath(std::getenv("ENROTH_MM8_MINOTAUR_DEFAULT_PATH"));
}

} // namespace mm8
