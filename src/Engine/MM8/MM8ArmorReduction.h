#pragma once

#include <cstdint>

namespace mm8 {

class Executable;

/** Exact positive binary32 coefficient. Armor multiplication is followed by truncation toward zero. */
struct ArmorDamageFraction {
    uint32_t significand = 0;
    unsigned binaryShift = 0;
};

struct ArmorReductionRules {
    ArmorDamageFraction plate;
    ArmorDamageFraction chain;
};

ArmorReductionRules decodeArmorReductionRules(const Executable &exe);
const ArmorReductionRules &armorReductionRules();

/**
 * @param damage                        Native signed32 incoming damage.
 * @param factor                        Decoded original coefficient.
 * @return                              Exact coefficient multiplication and truncation, without signed overflow.
 * @throws Exception                    When the factor is not a supported positive binary32 coefficient up to one.
 */
int applyArmorDamageReduction(int damage, const ArmorDamageFraction &factor);

} // namespace mm8
