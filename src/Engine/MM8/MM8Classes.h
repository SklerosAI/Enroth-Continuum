#pragma once

#include <optional>
#include <utility>

#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {

/**
 * @param nativeClass                   Class number as MM8 data stores it, from 0 to 15.
 * @return                              The engine class, or `std::nullopt` for a number outside that range.
 */
inline std::optional<Class> engineClass(int nativeClass) {
    if (nativeClass < 0 || nativeClass > std::to_underlying(CLASS_LAST_MM8) - std::to_underlying(CLASS_FIRST_MM8))
        return std::nullopt;
    return static_cast<Class>(std::to_underlying(CLASS_FIRST_MM8) + nativeClass);
}

/**
 * @param classType                     An engine class.
 * @return                              Its number in MM8 data, or `std::nullopt` for a class that isn't MM8's.
 */
inline std::optional<int> nativeClass(Class classType) {
    if (classType < CLASS_FIRST_MM8 || classType > CLASS_LAST_MM8)
        return std::nullopt;
    return std::to_underlying(classType) - std::to_underlying(CLASS_FIRST_MM8);
}

} // namespace mm8
