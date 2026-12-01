#include "MM8CharacterResistances.h"

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Character.h"
#include "Engine/MM8/MM8Resistance.h"

#include "Utility/Memory/Blob.h"

#include "MM8CharacterRecord.h"

static_assert(std::is_nothrow_move_assignable_v<Character>);
static constexpr size_t baseOffset = 0x1A08;
static constexpr size_t bonusOffset = 0x1A1E;
static_assert(baseOffset + 11 * 2 == bonusOffset);
static_assert(bonusOffset + 11 * 2 == 0x1A34);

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
    Character staged = *dst;
    for (const auto &pair : mm8::resistanceStorageBindings()) {
        staged.*pair.base = mm8::resistanceStorage(fields.base[pair.nativeIndex]);
        staged.*pair.bonus = mm8::resistanceStorage(fields.bonus[pair.nativeIndex]);
    }
    *dst = std::move(staged);
}

void captureMM8CharacterResistances(const Character &src, const MM8CharacterRecord &original, MM8CharacterRecord *dst) {
    MM8CharacterResistances fields = readMM8CharacterResistances(original);
    for (const auto &pair : mm8::resistanceStorageBindings()) {
        fields.base[pair.nativeIndex] = mm8::resistanceWord(src.*pair.base);
        fields.bonus[pair.nativeIndex] = mm8::resistanceWord(src.*pair.bonus);
    }
    MM8CharacterRecord staged = original;
    replaceMM8CharacterResistances(fields, &staged);
    *dst = std::move(staged);
}
