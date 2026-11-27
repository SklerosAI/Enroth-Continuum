#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "Utility/Exception.h"

namespace mm8 {

/** The last byte of the ODM description chooses one of three independent tile tables. */
inline std::string_view outdoorTileTable(int selector) {
    constexpr std::array<std::string_view, 3> names = {"dtile.bin", "dtile2.bin", "dtile3.bin"};
    if (selector < 0 || selector >= names.size())
        throw Exception("Invalid MM8 outdoor tile table {}", selector);
    return names[selector];
}

/** MM8-Rel.exe 0x47FE7D: the fourth selector covers all bytes from 198 through 255. */
inline int outdoorTileId(const std::array<int, 4> &bases, int localId, size_t tileCount) {
    if (localId < 0 || localId > 255)
        throw Exception("Invalid MM8 outdoor local tile {}", localId);
    const int id = localId < 90 ? localId : localId >= 198 ? bases[3] + localId - 198 :
        bases[(localId - 90) / 36] + (localId - 90) % 36;
    if (id < 0 || static_cast<size_t>(id) >= tileCount)
        throw Exception("Invalid MM8 outdoor global tile {}", id);
    return id;
}

} // namespace mm8
