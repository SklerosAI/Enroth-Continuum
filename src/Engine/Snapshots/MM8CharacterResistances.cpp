#include "MM8CharacterResistances.h"

#include <cstddef>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8CharacterRecord.h"

static_assert(std::is_nothrow_move_assignable_v<Character>);
static constexpr size_t baseOffset = 0x1A08;
static constexpr size_t bonusOffset = 0x1A1E;
static_assert(baseOffset + 11 * 2 == bonusOffset);
static_assert(bonusOffset + 11 * 2 == 0x1A34);

struct ResistancePair {
    size_t index;
    int16_t Character::*base;
    int16_t Character::*bonus;
};

static constexpr std::array<ResistancePair, 10> ownedPairs = {{
    {0, &Character::sResFireBase, &Character::sResFireBonus},
    {1, &Character::sResAirBase, &Character::sResAirBonus},
    {2, &Character::sResWaterBase, &Character::sResWaterBonus},
    {3, &Character::sResEarthBase, &Character::sResEarthBonus},
    // Native numeric EVT selectors0x38/0x43 own this pair; no extra combat resistance is inferred.
    {5, &Character::sResMagicBase, &Character::sResMagicBonus},
    {6, &Character::sResSpiritBase, &Character::sResSpiritBonus},
    {7, &Character::sResMindBase, &Character::sResMindBonus},
    {8, &Character::sResBodyBase, &Character::sResBodyBonus},
    // Native numeric EVT selectors0x35/0x40 and0x36/0x41 respectively. Physical0x37/0x42 are no-ops.
    {9, &Character::sResLightBase, &Character::sResLightBonus},
    {10, &Character::sResDarkBase, &Character::sResDarkBonus},
}};

MM8CharacterResistances readMM8CharacterResistances(const MM8CharacterRecord &record) {
    const auto bytes = record.bytes();
    auto word = [&bytes](size_t offset) {
        return static_cast<uint16_t>(std::to_integer<unsigned int>(bytes[offset]) |
                                     (std::to_integer<unsigned int>(bytes[offset + 1]) << 8));
    };
    MM8CharacterResistances result;
    for (size_t i = 0; i < result.base.size(); ++i) {
        result.base[i] = word(baseOffset + 2 * i);
        result.bonus[i] = word(bonusOffset + 2 * i);
    }
    return result;
}

void replaceMM8CharacterResistances(const MM8CharacterResistances &fields, MM8CharacterRecord *record) {
    const auto original = record->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    auto writeWord = [&bytes](size_t offset, uint16_t value) {
        bytes[offset] = static_cast<char>(value & 0xFF);
        bytes[offset + 1] = static_cast<char>(value >> 8);
    };
    for (size_t i = 0; i < fields.base.size(); ++i) {
        writeWord(baseOffset + 2 * i, fields.base[i]);
        writeWord(bonusOffset + 2 * i, fields.bonus[i]);
    }
    MM8CharacterRecord staged;
    deserialize(Blob::fromString(std::move(bytes)), &staged);
    *record = std::move(staged);
}

void applyMM8CharacterResistances(const MM8CharacterRecord &src, Character *dst) {
    const MM8CharacterResistances fields = readMM8CharacterResistances(src);
    for (const ResistancePair &pair : ownedPairs)
        if (fields.base[pair.index] > std::numeric_limits<int16_t>::max() ||
            fields.bonus[pair.index] > std::numeric_limits<int16_t>::max())
            throw Exception("Native MM8 resistance exceeds the current signed16 runtime capacity");
    Character staged = *dst;
    for (const ResistancePair &pair : ownedPairs) {
        staged.*pair.base = static_cast<int16_t>(fields.base[pair.index]);
        staged.*pair.bonus = static_cast<int16_t>(fields.bonus[pair.index]);
    }
    *dst = std::move(staged);
}

void captureMM8CharacterResistances(const Character &src, const MM8CharacterRecord &original, MM8CharacterRecord *dst) {
    MM8CharacterResistances fields = readMM8CharacterResistances(original);
    for (const ResistancePair &pair : ownedPairs) {
        const int base = src.*pair.base;
        const int bonus = src.*pair.bonus;
        if (base < 0 || bonus < 0)
            throw Exception("Negative runtime MM8 resistance cannot encode native unsigned16 semantics");
        fields.base[pair.index] = static_cast<uint16_t>(base);
        fields.bonus[pair.index] = static_cast<uint16_t>(bonus);
    }
    MM8CharacterRecord staged = original;
    replaceMM8CharacterResistances(fields, &staged);
    *dst = std::move(staged);
}
