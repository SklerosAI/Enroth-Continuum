#pragma once

#include <cassert>
#include <cstdint>
#include <utility>

#include "Engine/MM6/MM6Executable.h"
#include "Engine/Objects/MonsterEnums.h"

namespace mm6 {

/**
 * @offset 0x41CEC8
 * @param monster                       MM6 monster ID.
 * @return                              Picture offset relative to the shared portrait rectangle's top edge.
 */
inline int monsterPopupPictureOffset(MonsterId monster) {
    const int id = std::to_underlying(monster);
    assert(id >= 1 && id <= 173);
    const int offset = static_cast<std::int8_t>(executable().u8(0x4BD10C + (id - 1) / 3));
    // The shared popup crops the picture to 128 pixels and shifts its origin up by 40.
    return offset - 40;
}

} // namespace mm6
