#include "MM8CharacterBuffs.h"

#include <bit>
#include <cstddef>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8CharacterRecord.h"

static constexpr size_t buffOffset = 0x1A34;
static constexpr size_t buffStride = 16;
static constexpr size_t legacyBuffCount = 24;
static constexpr std::array<CharacterBuff, MM8CharacterBuffs::count> runtimeKeys = {
    CHARACTER_BUFF_RESIST_AIR, CHARACTER_BUFF_BLESS, CHARACTER_BUFF_RESIST_BODY, CHARACTER_BUFF_RESIST_EARTH,
    CHARACTER_BUFF_FATE, CHARACTER_BUFF_RESIST_FIRE, CHARACTER_BUFF_HAMMERHANDS, CHARACTER_BUFF_HASTE,
    CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_RESIST_MIND, CHARACTER_BUFF_PAIN_REFLECTION, CHARACTER_BUFF_PRESERVATION,
    CHARACTER_BUFF_REGENERATION, CHARACTER_BUFF_SHIELD, CHARACTER_BUFF_STONESKIN, CHARACTER_BUFF_ACCURACY,
    CHARACTER_BUFF_ENDURANCE, CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_LUCK, CHARACTER_BUFF_STRENGTH,
    CHARACTER_BUFF_PERSONALITY, CHARACTER_BUFF_SPEED, CHARACTER_BUFF_RESIST_WATER, CHARACTER_BUFF_WATER_WALK,
    CHARACTER_BUFF_MM8_GLAMOUR, CHARACTER_BUFF_MM8_LEVITATE, CHARACTER_BUFF_MM8_MISTFORM,
};

static_assert(buffOffset + MM8CharacterBuffs::count * buffStride == 0x1BE4);
static_assert(std::to_underlying(CHARACTER_BUFF_FIRST) == 0 && std::to_underlying(CHARACTER_BUFF_LAST) == 23);
static_assert(std::to_underlying(CHARACTER_BUFF_FIRST_MM8) == 24 && std::to_underlying(CHARACTER_BUFF_LAST_MM8) == 26);
static_assert(std::is_nothrow_move_assignable_v<Character>);

static uint64_t readUnsigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= std::to_integer<uint64_t>(bytes[offset + i]) << (8 * i);
    return result;
}

static void writeUnsigned(std::string *bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
}

static void requireRuntimeFields(const MM8CharacterBuff &buff, size_t nativeIndex) {
    if (buff.expireTimeTicks < 0 || buff.mastery > std::to_underlying(MASTERY_GRANDMASTER) ||
        buff.caster != 0 || buff.flags != 0 || (buff.overlayId != 0 && runtimeKeys[nativeIndex] != CHARACTER_BUFF_HAMMERHANDS))
        throw Exception("Native MM8 personal buff has unsupported time, mastery or caster/flag/overlay metadata");
}

static const SpellBuff &runtimeBuff(const Character &character, size_t nativeIndex) {
    const CharacterBuff key = runtimeKeys[nativeIndex];
    return nativeIndex < legacyBuffCount ? character.pCharacterBuffs[key] : character.mm8CharacterBuffs[key];
}

static SpellBuff &runtimeBuff(Character *character, size_t nativeIndex) {
    const CharacterBuff key = runtimeKeys[nativeIndex];
    return nativeIndex < legacyBuffCount ? character->pCharacterBuffs[key] : character->mm8CharacterBuffs[key];
}

MM8CharacterBuffs readMM8CharacterBuffs(const MM8CharacterRecord &record) {
    MM8CharacterBuffs result;
    const auto bytes = record.bytes();
    for (size_t index = 0; index < result.buffs.size(); ++index) {
        const size_t offset = buffOffset + index * buffStride;
        MM8CharacterBuff &buff = result.buffs[index];
        buff.expireTimeTicks = std::bit_cast<int64_t>(readUnsigned(bytes, offset, 8));
        buff.power = readUnsigned(bytes, offset + 8, 2);
        buff.mastery = readUnsigned(bytes, offset + 10, 2);
        buff.overlayId = readUnsigned(bytes, offset + 12, 2);
        buff.caster = readUnsigned(bytes, offset + 14, 1);
        buff.flags = readUnsigned(bytes, offset + 15, 1);
    }
    return result;
}

void replaceMM8CharacterBuffs(const MM8CharacterBuffs &fields, MM8CharacterRecord *record) {
    Blob original;
    serialize(*record, &original);
    std::string bytes(original.str());
    for (size_t index = 0; index < fields.buffs.size(); ++index) {
        const size_t offset = buffOffset + index * buffStride;
        const MM8CharacterBuff &buff = fields.buffs[index];
        writeUnsigned(&bytes, offset, 8, std::bit_cast<uint64_t>(buff.expireTimeTicks));
        writeUnsigned(&bytes, offset + 8, 2, buff.power);
        writeUnsigned(&bytes, offset + 10, 2, buff.mastery);
        writeUnsigned(&bytes, offset + 12, 2, buff.overlayId);
        writeUnsigned(&bytes, offset + 14, 1, buff.caster);
        writeUnsigned(&bytes, offset + 15, 1, buff.flags);
    }
    deserialize(Blob::fromString(std::move(bytes)), record);
}

void applyMM8CharacterBuffs(const MM8CharacterBuffs &fields, Character *character) {
    for (size_t index = 0; index < fields.buffs.size(); ++index)
        requireRuntimeFields(fields.buffs[index], index);
    Character staged = *character;
    for (size_t index = 0; index < fields.buffs.size(); ++index) {
        const MM8CharacterBuff &source = fields.buffs[index];
        SpellBuff &target = runtimeBuff(&staged, index);
        target.expireTime = Time::fromTicks(source.expireTimeTicks);
        target.power = source.power;
        target.skillMastery = static_cast<Mastery>(source.mastery);
        target.overlayId = source.overlayId;
        target.caster = 0;
        target.isGM = false;
    }
    *character = std::move(staged);
}

MM8CharacterBuffs captureMM8CharacterBuffs(const Character &character) {
    MM8CharacterBuffs result;
    for (size_t index = 0; index < result.buffs.size(); ++index) {
        const SpellBuff &source = runtimeBuff(character, index);
        const int mastery = std::to_underlying(source.skillMastery);
        const int64_t ticks = source.expireTime.ticks();
        const bool clearedPayload = source.power == 0 && mastery == 0 && source.overlayId == 0;
        // A common runtime Reset has an external source sentinel, unlike native personal caster metadata.
        if (ticks == 0 && clearedPayload && source.caster == -1 && !source.isGM)
            continue;
        // Expiry retains supported literal personal metadata. Reset-then-expiry is not a native expiry shape.
        const bool expired = ticks == -1 && clearedPayload && source.caster == 0 && !source.isGM;
        if ((ticks < 0 && !expired) || mastery < 0 || mastery > std::to_underlying(MASTERY_GRANDMASTER) ||
            source.caster != 0 || source.isGM ||
            (source.overlayId != 0 && runtimeKeys[index] != CHARACTER_BUFF_HAMMERHANDS))
            throw Exception("Runtime MM8 personal buff has unsupported time, mastery or caster/flag/overlay metadata");
        MM8CharacterBuff &target = result.buffs[index];
        target.expireTimeTicks = expired ? 0 : ticks;
        target.power = source.power;
        target.mastery = mastery;
        target.overlayId = source.overlayId;
    }
    return result;
}
