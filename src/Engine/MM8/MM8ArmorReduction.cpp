#include "MM8ArmorReduction.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

static ArmorDamageFraction decodeFactor(const Executable &exe, uint32_t instruction) {
    if (exe.u8(instruction) != 0xD8 || exe.u8(instruction + 1) != 0x0D)
        throw Exception("MM8 armor reduction has no original multiplication at0x{:X}", instruction);
    const uint32_t bits = exe.u32(exe.u32(instruction + 2));
    const unsigned exponent = (bits >> 23) & 255;
    const uint32_t mantissa = bits & 0x7FFFFF;
    if (bits >> 31 || exponent < 96 || exponent > 127 || (exponent == 127 && mantissa))
        throw Exception("MM8 armor reduction coefficient is outside its supported positive range");
    return {0x800000 | mantissa, 150 - exponent};
}

ArmorReductionRules decodeArmorReductionRules(const Executable &exe) {
    return {decodeFactor(exe, 0x48EA73), decodeFactor(exe, 0x48EA8F)};
}

const ArmorReductionRules &armorReductionRules() {
    static const auto result = decodeArmorReductionRules(executable());
    return result;
}

int applyArmorDamageReduction(int damage, const ArmorDamageFraction &factor) {
    if (factor.binaryShift < 23 || factor.binaryShift > 54 || factor.significand < 0x800000 ||
        factor.significand > 0xFFFFFF || factor.significand > (int64_t{1} << factor.binaryShift))
        throw Exception("MM8 armor reduction needs a validated binary32 coefficient");
    return static_cast<int>((int64_t{damage} * factor.significand) / (int64_t{1} << factor.binaryShift));
}

} // namespace mm8
