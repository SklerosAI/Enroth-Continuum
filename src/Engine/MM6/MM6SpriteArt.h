#pragma once

#include <string>
#include <string_view>

#include "Engine/GameTitle.h"

namespace mm6 {

/**
 * @param title                         Running title.
 * @param filename                      Lowercase sprite name whose original lookup failed.
 * @return                              Fallback name for MM6's six Destroy Undead frames, or empty for other names.
 */
inline std::string fallbackSpriteName(GameTitle title, std::string_view filename) {
    if (title == GameTitle::MM6 && filename.size() == 8 && filename.starts_with("proje23") &&
        filename.back() >= 'a' && filename.back() <= 'f')
        return std::string("proj23") + filename.back();
    return {};
}

} // namespace mm6
