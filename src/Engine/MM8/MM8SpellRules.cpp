#include "MM8SpellRules.h"

#include <cstdint>
#include <string>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"
#include "Utility/Sha256.h"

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

bool originalNumericSpellBank(const Executable &exe) {
    std::string bytes;
    bytes.reserve(kSpellRowCount * spellRowSize);
    try {
        for (std::uint32_t i = 0; i < kSpellRowCount * spellRowSize; ++i)
            bytes.push_back(static_cast<char>(exe.u8(spellTableAddress + i)));
    } catch (const Exception &) {
        return false; // A provider may expose decoded fields without the original bank's complete opaque tail.
    }
    // Identity covers all133 complete20-byte rows. Version headers or a single native-looking65 row grant no authority.
    return sha256(bytes) == "a0e5ad9b032b26b982a4875d0f6d637f438bac6df3e8a1ca0afb1c5b44466b75";
}

} // namespace

std::array<SpellRule, kSpellRowCount> decodeSpellRules(const Executable &exe, bool fixPsychicShock) {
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
    if (fixPsychicShock && originalNumericSpellBank(exe))
        result[65].damageDiceSides = 12; // K2 changes sides, not count: generic damage is12 + skill-level dice.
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
