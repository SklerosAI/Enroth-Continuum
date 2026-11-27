#pragma once

#include <array>
#include <string>

#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {

class Executable;

inline constexpr int kStartingFaceCount = 24; // Native creation cycle at 0x43435A..0x434368.
inline constexpr int kPortraitCount = 30;
inline constexpr int kClassFaceCount = 28;

/** Native portrait names and the face/voice dispatch used for starting class and sex. */
struct PortraitRules {
    std::array<std::string, kPortraitCount> stems;
    std::array<int, kClassFaceCount> nativeClasses;
    std::array<Sex, kClassFaceCount> sexes;
};

PortraitRules decodePortraitRules(const Executable &exe);
const PortraitRules &portraitRules();

inline constexpr bool isStartingClass(int nativeClass) {
    return nativeClass >= 0 && nativeClass <= 12 && nativeClass % 2 == 0;
}

} // namespace mm8
