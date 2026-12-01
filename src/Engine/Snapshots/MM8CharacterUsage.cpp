#include "MM8CharacterUsage.h"

#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>

#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr size_t potionOffset = 0x48C;
static constexpr size_t divineOffset = 0x1D24;
static constexpr size_t armageddonOffset = 0x1D25;
static constexpr std::array<Attribute, 7> potionAttributes = {
    ATTRIBUTE_LUCK, ATTRIBUTE_SPEED, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_ENDURANCE,
    ATTRIBUTE_PERSONALITY, ATTRIBUTE_ACCURACY, ATTRIBUTE_MIGHT
};
static_assert(potionOffset + 7 * 4 == 0x4A8);
static_assert(armageddonOffset + 1 < MM8CharacterRecord::byteSize);

static uint32_t readDword(const MM8CharacterRecord &record, size_t offset) {
    uint32_t result = 0;
    for (size_t byte = 0; byte < 4; ++byte)
        result |= static_cast<uint32_t>(std::to_integer<unsigned int>(record.bytes()[offset + byte])) << (8 * byte);
    return result;
}

static void writeDword(std::string *bytes, size_t offset, uint32_t value) {
    for (size_t byte = 0; byte < 4; ++byte)
        (*bytes)[offset + byte] = static_cast<char>((value >> (8 * byte)) & 255);
}

static void requireRuntimeUsage(const MM8CharacterUsage &fields) {
    for (uint32_t flag : fields.pureStatPotionUsed)
        if (flag > 1)
            throw Exception("Native MM8 potion receipt is not a canonical runtime boolean");
    if (fields.divineInterventionCasts > std::numeric_limits<char>::max() ||
        fields.armageddonCasts > std::numeric_limits<char>::max())
        throw Exception("Native MM8 daily spell counter exceeds runtime char capacity");
}

MM8CharacterUsage readMM8CharacterUsage(const MM8CharacterRecord &record) {
    MM8CharacterUsage result;
    for (size_t index = 0; index < result.pureStatPotionUsed.size(); ++index)
        result.pureStatPotionUsed[index] = readDword(record, potionOffset + 4 * index);
    result.divineInterventionCasts = std::to_integer<uint8_t>(record.bytes()[divineOffset]);
    result.armageddonCasts = std::to_integer<uint8_t>(record.bytes()[armageddonOffset]);
    return result;
}

void replaceMM8CharacterUsage(const MM8CharacterUsage &fields, MM8CharacterRecord *record) {
    std::string bytes(reinterpret_cast<const char *>(record->bytes().data()), record->bytes().size());
    for (size_t index = 0; index < fields.pureStatPotionUsed.size(); ++index)
        writeDword(&bytes, potionOffset + 4 * index, fields.pureStatPotionUsed[index]);
    bytes[divineOffset] = static_cast<char>(fields.divineInterventionCasts);
    bytes[armageddonOffset] = static_cast<char>(fields.armageddonCasts);
    deserialize(Blob::fromString(std::move(bytes)), record);
}

void applyMM8CharacterUsage(const MM8CharacterUsage &fields, Character *character) {
    requireRuntimeUsage(fields);
    Character staged = *character;
    for (size_t index = 0; index < potionAttributes.size(); ++index)
        staged._pureStatPotionUsed[potionAttributes[index]] = fields.pureStatPotionUsed[index] != 0;
    staged.uNumDivineInterventionCastsThisDay = static_cast<char>(fields.divineInterventionCasts);
    staged.uNumArmageddonCasts = static_cast<char>(fields.armageddonCasts);
    *character = std::move(staged);
}

MM8CharacterUsage captureMM8CharacterUsage(const Character &character) {
    const int divine = character.uNumDivineInterventionCastsThisDay;
    const int armageddon = character.uNumArmageddonCasts;
    if (divine < 0 || armageddon < 0)
        throw Exception("MM8 daily spell counters cannot capture negative runtime chars");
    MM8CharacterUsage result;
    for (size_t index = 0; index < potionAttributes.size(); ++index)
        result.pureStatPotionUsed[index] = character._pureStatPotionUsed[potionAttributes[index]];
    result.divineInterventionCasts = static_cast<uint8_t>(divine);
    result.armageddonCasts = static_cast<uint8_t>(armageddon);
    return result;
}
