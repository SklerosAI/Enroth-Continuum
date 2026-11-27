#include "MM8SpellRules.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

constexpr std::uint32_t spellTableAddress = 0x4F6860;
constexpr std::uint32_t spellRowSize = 20;

} // namespace

std::array<SpellRule, kSpellRowCount> decodeSpellRules(const Executable &exe) {
    std::array<SpellRule, kSpellRowCount> result;
    for (int spell = 0; spell < kSpellRowCount; spell++) {
        const std::uint32_t row = spellTableAddress + spell * spellRowSize;
        SpellRule &rule = result[spell];
        for (int mastery = 0; mastery < 4; mastery++) {
            rule.mana[mastery] = exe.i16(row + 2 * mastery);
            rule.recovery[mastery] = exe.i16(row + 8 + 2 * mastery);
            if (rule.mana[mastery] < 0 || rule.recovery[mastery] < 0)
                throw Exception("'{}' spell {} has a negative cost or recovery at 0x{:X}", exe.displayPath(), spell, row);
        }
        rule.damageAdd = exe.u8(row + 16);
        rule.damageDiceSides = exe.u8(row + 17);
    }
    return result;
}

} // namespace mm8
