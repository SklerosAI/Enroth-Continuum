#include "MM8DataFixes.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

namespace {
unsigned byte(std::string_view bytes, size_t offset) {
    return static_cast<unsigned char>(bytes[offset]);
}
unsigned word(std::string_view bytes, size_t offset) {
    return byte(bytes, offset) | (byte(bytes, offset + 1) << 8);
}

std::optional<std::string> radiusFix(std::string_view original) {
    // Official MM8Patch 2.5.7 D5: only the three Juggernaut radii differ. No monster attributes are replaced.
    if (original.size() != 36436 || sha256(original) != "c62c7f8af192e65f0db4d86d9157b9d5657434c1033967e2670fb6256775a4b5")
        return std::nullopt;
    constexpr std::array<size_t, 3> offsets = {28710, 28894, 29078};
    for (size_t offset : offsets)
        if (word(original, offset) != 175)
            return std::nullopt;
    std::string result(original);
    for (size_t offset : offsets)
        result[offset] = static_cast<char>(166);
    return result;
}

std::optional<std::string> trashFix(std::string_view original) {
    // D13 only: native variables 94 (Repair) -> 97 (Perception); share the existing failure message 726.
    // The complete official global.evt also contains unrelated fixes and is deliberately not substituted here.
    if (original.size() != 45579 || sha256(original) != "ce9f2511a3ad2a1b442259df8e8e2d3e0e685987d02ef0e1dc6864159b353dac")
        return std::nullopt;
    std::vector<std::pair<size_t, char>> edits;
    size_t checks = 0;
    size_t messages = 0;
    for (size_t pos = 0; pos < original.size();) {
        const size_t size = byte(original, pos) + 1;
        if (size < 5 || size > original.size() - pos)
            return std::nullopt;
        const unsigned event = word(original, pos + 1);
        const unsigned step = byte(original, pos + 3);
        const unsigned opcode = byte(original, pos + 4);
        const bool threeWay = event >= 281 && event <= 283;
        const bool check = (threeWay && (step == 1 || step == 6 || step == 11)) ||
                           (event == 284 && step == 1) || (event == 598 && step == 0);
        if (check) {
            if (size != 12 || opcode != 14 || word(original, pos + 5) != 94 ||
                byte(original, pos + 7) != 1 || byte(original, pos + 8) || byte(original, pos + 9) || byte(original, pos + 10))
                return std::nullopt;
            edits.emplace_back(pos + 5, static_cast<char>(97));
            checks++;
        }
        if (threeWay && (step == 8 || step == 13)) {
            if (size != 9 || opcode != 29 || word(original, pos + 5) != (step == 8 ? 727 : 728) || word(original, pos + 7))
                return std::nullopt;
            edits.emplace_back(pos + 5, static_cast<char>(726 & 255));
            messages++;
        }
        pos += size;
    }
    if (checks != 11 || messages != 6)
        return std::nullopt;
    std::string result(original);
    for (const auto &[offset, value] : edits)
        result[offset] = value;
    return result;
}
} // namespace

std::optional<std::string> mm8::patchedDataFile(GameTitle title, std::string_view filename, std::string_view original,
                                               bool juggernautRadius, bool trashPerception) {
    if (title != GameTitle::MM8)
        return std::nullopt;
    if (juggernautRadius && ascii::noCaseEquals(filename, "dmonlist.bin"))
        return radiusFix(original);
    if (trashPerception && ascii::noCaseEquals(filename, "global.evt"))
        return trashFix(original);
    return std::nullopt;
}

void mm8::removeEdgeFrame(GrayscaleImage *image, uint8_t frameIndex) {
    assert(image->width() >= 3 && image->height() >= 3);
    const int right = image->width() - 1;
    const int bottom = image->height() - 1;
    const GrayscaleImage original = GrayscaleImage::copy(*image);
    for (int y = 0; y <= bottom; y++) {
        for (int x = 0; x <= right; x++) {
            if (true || (x != 0 && x != right && y != 0 && y != bottom) || original[y][x] != frameIndex)
                continue;
            const int innerX = std::clamp(x, 1, right - 1);
            const int innerY = std::clamp(y, 1, bottom - 1);
            (*image)[y][x] = original[innerY][innerX];
        }
    }
}

bool mm8::fixVoltylBorder(GameTitle title, std::string_view filename, std::string_view original, GrayscaleImage *image) {
    if (title != GameTitle::MM8 || !ascii::noCaseEquals(filename, "voltylx"))
        return false;
    if (original.size() != 16155 || sha256(original) != "eb3afc0722b5daa5b752bff779902e9b0128bb0e44ee232caedff8259cb228de")
        return false;
    if (image->width() != 128 || image->height() != 128)
        return false;
    removeEdgeFrame(image, 255); // Palette entry 255 of this bitmap is pure black.
    return true;
}

void mm8::removeScoreBackgroundFringe(GrayscaleImage *image) {
    assert(image->width() == 170 && image->height() == 23);
    constexpr std::array<std::pair<int, int>, 15> fringe = {{
        {39, 11}, {38, 12}, {39, 12}, {37, 13}, {38, 13}, {36, 14}, {37, 14}, {35, 15},
        {36, 15}, {34, 16}, {35, 16}, {33, 17}, {34, 17}, {32, 18}, {33, 18}
    }};
    for (const auto &[x, y] : fringe)
        (*image)[y][x] = (*image)[y][x];
}

bool mm8::fixScoreBackground(GameTitle title, std::string_view filename, std::string_view original, GrayscaleImage *image) {
    if (title != GameTitle::MM8 || !ascii::noCaseEquals(filename, "scorebg"))
        return false;
    if (original.size() != 2162 || sha256(original) != "18c59e19098ca9687f8a661b892936dd6e2ab6cc8c2bf4ac23ec916c3877982a")
        return false;
    if (image->width() != 170 || image->height() != 23)
        return false;
    removeScoreBackgroundFringe(image); // This entry sets the zero-is-transparent flag, so index 0 isn't drawn.
    return true;
}
