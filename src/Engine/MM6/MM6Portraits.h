#pragma once

#include <optional>
#include <string>

namespace mm6 {

inline constexpr int kNativePortraitFaceCount = 12;
inline constexpr int kPortraitFaceCount = kNativePortraitFaceCount + 2;
inline constexpr int kPortraitFrameCount = 53;
inline constexpr int kMasculineFaceCount = 8;

inline constexpr bool isValidPortraitFace(int face) {
    return face >= 0 && face < kPortraitFaceCount;
}

inline constexpr bool isFemininePortraitFace(int face) {
    return face >= kMasculineFaceCount && face < kNativePortraitFaceCount;
}

inline constexpr bool isMinotaurPortraitFace(int face) {
    return face >= kNativePortraitFaceCount && face < kPortraitFaceCount;
}

inline constexpr int portraitVoice(int face) {
    return isMinotaurPortraitFace(face) ? face - kNativePortraitFaceCount : face;
}

inline constexpr bool isValidPortraitFrame(int frame) {
    return frame >= 1 && frame <= kPortraitFrameCount;
}

// The owner's original executable orders eight masculine and four feminine
// frame families. Form the archive stem without carrying an asset inventory.
inline std::optional<std::string> portraitStem(int face) {
    if (!isValidPortraitFace(face))
        return std::nullopt;

    if (isMinotaurPortraitFace(face))
        return face == kNativePortraitFaceCount ? "mm8-minotaur/pc21-" : "mm8-minotaur/pc22-";

    const int withinFamily = face < kMasculineFaceCount ? face : face - kMasculineFaceCount;
    std::string result = face < kMasculineFaceCount ? "male" : "girl";
    result += static_cast<char>('a' + withinFamily);
    return result;
}

}  // namespace mm6
