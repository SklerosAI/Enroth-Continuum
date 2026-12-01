#include "MM8PartyBuffs.h"

#include <bit>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Party.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8PartyRecord.h"

static constexpr size_t buffOffset = 0x8A8;
static constexpr size_t buffStride = 16;
static constexpr std::array<PartyBuff, MM8PartyBuffs::count> runtimeKeys = {
    PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_BODY, PARTY_BUFF_DAY_OF_GODS, PARTY_BUFF_DETECT_LIFE,
    PARTY_BUFF_RESIST_EARTH, PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_FLY,
    PARTY_BUFF_HASTE, PARTY_BUFF_HEROISM, PARTY_BUFF_IMMOLATION, PARTY_BUFF_INVISIBILITY,
    PARTY_BUFF_RESIST_MIND, PARTY_BUFF_PROTECTION_FROM_MAGIC, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN,
    PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_WATER_WALK, PARTY_BUFF_WIZARD_EYE,
};
static_assert(buffOffset + MM8PartyBuffs::count * buffStride == 0x9E8);
static_assert(std::is_nothrow_move_assignable_v<Party>);

static uint64_t readUnsigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= std::to_integer<uint64_t>(bytes[offset + i]) << (8 * i);
    return result;
}

static void writeUnsigned(std::string *bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 255);
}

static void requireWidths(const MM8PartyBuff &buff) {
    if (buff.power > UINT16_MAX || buff.mastery > UINT16_MAX || buff.overlayId > UINT16_MAX ||
        buff.caster > UINT8_MAX || buff.flags > UINT8_MAX)
        throw Exception("MM8 party buff field exceeds its native word/byte backing");
}

static void requireRuntimeFields(const MM8PartyBuff &buff) {
    requireWidths(buff);
    if (buff.expireTimeTicks < 0 || buff.mastery > std::to_underlying(MASTERY_GRANDMASTER) ||
        buff.caster > MM8PartyRecord::rosterSize || buff.flags > 1)
        throw Exception("Native MM8 party buff has unsupported expiry, mastery, caster or flag metadata");
}

static void requireMM8(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("MM8 party buff projection needs an MM8 Party");
}

MM8PartyBuffs readMM8PartyBuffs(const MM8PartyRecord &src) {
    MM8PartyBuffs result;
    const auto bytes = src.bytes();
    for (size_t i = 0; i < result.buffs.size(); ++i) {
        const size_t offset = buffOffset + i * buffStride;
        auto &buff = result.buffs[i];
        buff.expireTimeTicks = std::bit_cast<int64_t>(readUnsigned(bytes, offset, 8));
        buff.power = readUnsigned(bytes, offset + 8, 2);
        buff.mastery = readUnsigned(bytes, offset + 10, 2);
        buff.overlayId = readUnsigned(bytes, offset + 12, 2);
        buff.caster = readUnsigned(bytes, offset + 14, 1);
        buff.flags = readUnsigned(bytes, offset + 15, 1);
    }
    return result;
}

void replaceMM8PartyBuffs(const MM8PartyBuffs &fields, MM8PartyRecord *dst) {
    for (const auto &buff : fields.buffs)
        requireWidths(buff);
    const auto original = dst->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    for (size_t i = 0; i < fields.buffs.size(); ++i) {
        const size_t offset = buffOffset + i * buffStride;
        const auto &buff = fields.buffs[i];
        writeUnsigned(&bytes, offset, 8, std::bit_cast<uint64_t>(buff.expireTimeTicks));
        writeUnsigned(&bytes, offset + 8, 2, buff.power);
        writeUnsigned(&bytes, offset + 10, 2, buff.mastery);
        writeUnsigned(&bytes, offset + 12, 2, buff.overlayId);
        writeUnsigned(&bytes, offset + 14, 1, buff.caster);
        writeUnsigned(&bytes, offset + 15, 1, buff.flags);
    }
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *dst = std::move(staged);
}

void applyMM8PartyBuffs(const MM8PartyRecord &src, Party *dst) {
    requireMM8(*dst);
    const auto fields = readMM8PartyBuffs(src);
    for (const auto &buff : fields.buffs)
        requireRuntimeFields(buff);
    auto staged = std::make_unique<Party>(*dst);
    for (size_t i = 0; i < fields.buffs.size(); ++i) {
        const auto &source = fields.buffs[i];
        auto &target = staged->pPartyBuffs[runtimeKeys[i]];
        target.expireTime = Time::fromTicks(source.expireTimeTicks);
        target.power = static_cast<uint16_t>(source.power);
        target.skillMastery = static_cast<Mastery>(source.mastery);
        target.overlayId = static_cast<uint16_t>(source.overlayId);
        target.caster = static_cast<int>(source.caster) - 1;
        target.isGM = source.flags != 0;
    }
    *dst = std::move(*staged);
}

void captureMM8PartyBuffs(const Party &src, const MM8PartyRecord &original, MM8PartyRecord *dst) {
    requireMM8(src);
    MM8PartyBuffs fields;
    for (size_t i = 0; i < fields.buffs.size(); ++i) {
        const auto &source = src.pPartyBuffs[runtimeKeys[i]];
        auto &target = fields.buffs[i];
        const int mastery = std::to_underlying(source.skillMastery);
        if (source.caster < -1 || source.caster >= MM8PartyRecord::rosterSize ||
            mastery < 0 || mastery > std::to_underlying(MASTERY_GRANDMASTER))
            throw Exception("Runtime MM8 party buff has unsupported native caster or mastery");
        target.expireTimeTicks = source.expireTime.ticks();
        if (target.expireTimeTicks == -1 && source.power == 0 && mastery == 0 && source.overlayId == 0)
            target.expireTimeTicks = 0;
        target.power = source.power;
        target.mastery = mastery;
        target.overlayId = source.overlayId;
        target.caster = source.caster + 1;
        target.flags = source.isGM;
        requireRuntimeFields(target);
    }
    MM8PartyRecord staged = original;
    replaceMM8PartyBuffs(fields, &staged);
    *dst = std::move(staged);
}
