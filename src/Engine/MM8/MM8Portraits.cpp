#include "MM8Portraits.h"

#include <array>
#include <cstdint>
#include <string>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

PortraitRules decodePortraitRules(const Executable &exe) {
    PortraitRules rules;
    for (int face = 0; face < kPortraitCount; ++face) {
        const auto stem = exe.string(exe.u32(0x4FEB88 + face * 4));
        if (!stem || stem->empty())
            throw Exception("MM8 portrait {} has no valid archive stem", face);
        rules.stems[face] = *stem;
    }
    for (int face = 0; face < kClassFaceCount; ++face) {
        const int branch = exe.u8(0x4911FB + face);
        if (branch > 8)
            throw Exception("MM8 portrait {} has an unsupported class branch", face);
        const std::uint32_t target = exe.u32(0x4911D7 + branch * 4);
        switch (target) {
        case 0x4911D6: rules.nativeClasses[face] = 4; break;
        case 0x4911B8: rules.nativeClasses[face] = 2; break;
        case 0x4911BC: rules.nativeClasses[face] = 0; break;
        case 0x4911BF: rules.nativeClasses[face] = 12; break;
        case 0x4911C3: rules.nativeClasses[face] = 10; break;
        case 0x4911C7: rules.nativeClasses[face] = 8; break;
        case 0x4911CB: rules.nativeClasses[face] = 6; break;
        case 0x4911CF: rules.nativeClasses[face] = 14; break;
        case 0x4911D3: rules.nativeClasses[face] = 1; break;
        default: throw Exception("MM8 portrait {} has an unsupported class dispatch target", face);
        }
        switch (exe.u32(0x491240 + face * 4)) {
        case 0x49123A: rules.sexes[face] = SEX_FEMALE; break;
        case 0x49123D: rules.sexes[face] = SEX_MALE; break;
        default: throw Exception("MM8 portrait {} has an unsupported sex dispatch target", face);
        }
    }
    return rules;
}

const PortraitRules &portraitRules() {
    static const PortraitRules rules = decodePortraitRules(executable());
    return rules;
}

} // namespace mm8
