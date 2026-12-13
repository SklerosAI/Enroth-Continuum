#include "MM8SpellAim.h"

#include <array>

#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"

Vec3f mm8::spellAimOrigin(Vec3f partyPosition, int partyHeight, int viewYaw, int occupiedSlot) {
    if (occupiedSlot < 0 || occupiedSlot >= 5)
        throw Exception("MM8 spell aim requires an occupied slot0..4");
    // MM8-Rel.exe404486..40450B resolves the native roster reference to a zero-based occupied index.
    // 4044AF..4045CB:0center,1+24,2+8,3-8,4-24. Create42EAEA has a DIFFERENT native table.
    static constexpr std::array<int, 5> sideways = {0, 24, 8, -8, -24};
    return partyPosition + Vec3f(0, 0, partyHeight / 3) +
        Vec3f::fromPolar(sideways[occupiedSlot], viewYaw + TrigLUT.uIntegerHalfPi, 0);
}
