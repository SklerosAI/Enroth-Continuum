#include "MM8CreationItems.h"

#include <array>
#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

std::array<CreationSkillGrant, kSkillCount> decodeCreationItems(const Executable &exe) {
    std::array<CreationSkillGrant, kSkillCount> result;
    for (int skill = 0; skill < kSkillCount; ++skill) {
        const std::uint32_t target = exe.u32(0x4960EF + skill * 4);
        CreationSkillGrant &grant = result[skill];
        if (target == 0x496084)
            continue; // Native no-grant branch.
        if (target >= 0x495F36 && target <= 0x495F7C && (target - 0x495F36) % 7 == 0) {
            if (exe.u8(target) != 0x6A)
                throw Exception("MM8 skill {} has an unsupported starting equipment instruction", skill);
            grant.item = exe.u8(target + 1);
        } else if (target == 0x49605D) {
            if (exe.u8(target) != 0x68)
                throw Exception("MM8 starting reagent dispatch has an unsupported bottle instruction");
            grant.item = exe.u32(target + 1);
            grant.reagent = true;
        } else if ((target >= 0x495F83 && target <= 0x495FE7 && (target - 0x495F83) % 25 == 0) ||
                   target == 0x496000 || target == 0x496016 || target == 0x49602C) {
            if (exe.u8(target) != 0x68 || exe.u8(target + 13) != 0xC6 || exe.u8(target + 14) != 0x86 || exe.u8(target + 19) != 1)
                throw Exception("MM8 skill {} has an unsupported starting spellbook instruction", skill);
            grant.item = exe.u32(target + 1);
            grant.nativeSpell = exe.u32(target + 15) - 0x405;
        } else if (target == 0x496042 || target == 0x49604B || target == 0x496054) {
            if (exe.u8(target) != 0xC6 || exe.u8(target + 1) != 0x86 || exe.u8(target + 6) != 1)
                throw Exception("MM8 skill {} has an unsupported starting racial spell instruction", skill);
            grant.nativeSpell = exe.u32(target + 2) - 0x405;
        } else {
            throw Exception("MM8 skill {} has an unsupported starting item dispatch target", skill);
        }
        if (grant.item < 0 || grant.item > 802 || grant.nativeSpell < 0 || grant.nativeSpell > 132)
            throw Exception("MM8 skill {} has unrepresentable starting item or spell metadata", skill);
    }
    return result;
}

const std::array<CreationSkillGrant, kSkillCount> &creationItems() {
    static const auto grants = decodeCreationItems(executable());
    return grants;
}

} // namespace mm8
