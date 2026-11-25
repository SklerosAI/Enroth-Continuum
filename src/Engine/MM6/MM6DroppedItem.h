#pragma once

#include "Utility/Math/TrigLut.h"

namespace mm6 {

/**
 * @offset 0x45B880
 *
 * @param partyYaw                      Party facing in game angles.
 * @param mouseX                        Horizontal pointer position in render coordinates.
 * @param viewportCenterX               Horizontal center of the game view.
 * @return                              Horizontal throw direction. MM6.exe initializes its mouse-ray depth to 2000
 *                                      at 0x420CD2 and adds the ray's angle to the party yaw at 0x42008A.
 */
inline int droppedItemYaw(int partyYaw, int mouseX, int viewportCenterX) {
    return (partyYaw + TrigLUT.atan2(mouseX - viewportCenterX, 2000) - TrigLUT.uIntegerHalfPi) & TrigLUT.uDoublePiMask;
}

} // namespace mm6
