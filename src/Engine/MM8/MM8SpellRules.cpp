#include "MM8SpellRules.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

constexpr std::uint32_t spellTableAddress = 0x4F6860;
constexpr std::uint32_t spellRowSize = 20;
constexpr std::uint32_t spellSoundAddress = 0x50012E;
constexpr std::uint32_t spellObjectAddress = 0x4F6638;
constexpr std::uint32_t spellObjectRowSize = 4; // The exe reads the low half only.

int presentationId(const Executable &exe, std::uint32_t address, int spell) {
    const int value = exe.i16(address);
    if (value < 0)
        throw Exception("'{}' spell {} has a negative sound or object id at 0x{:X}", exe.displayPath(), spell, address);
    return value;
}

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

SpellPresentation decodeSpellPresentation(const Executable &exe) {
    SpellPresentation result;
    for (int spell = 1; spell < kSpellRowCount; spell++)
        result.sounds[spell] = presentationId(exe, spellSoundAddress + 2 * (spell - 1), spell);
    for (int spell = 1; spell < kSpellObjectRowCount; spell++)
        result.objects[spell] = presentationId(exe, spellObjectAddress + spellObjectRowSize * (spell - 1), spell);
    return result;
}

} // namespace mm8
