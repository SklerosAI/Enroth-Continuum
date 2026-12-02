#include "MM8CharacterRecord.h"

#include <array>
#include <cstring>
#include <limits>
#include <string_view>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

// Relative offsets corroborated against the native GOG roster loader and spell consumers.
static constexpr size_t experienceOffset = 0xA0;
static constexpr size_t healthOffset = 0x1BF8;
static constexpr size_t manaOffset = 0x1BFC;
static constexpr size_t skillPointsOffset = 0x1BF4;
static constexpr size_t baseLevelOffset = 0x372;
static constexpr size_t levelBonusOffset = 0x374;
static constexpr size_t nameOffset = 0xA8;
static constexpr size_t nameWidth = 32;
static constexpr size_t biographyOffset = 0xC8;
static constexpr size_t biographyWidth = 650;
static constexpr size_t classOffset = 0x352;
static constexpr size_t skillsOffset = 0x378;
static constexpr size_t spellsOffset = 0x406;
static constexpr size_t receiptOffset = 0x1BF0;
static constexpr size_t bookOffset = 0x1C44;
static constexpr size_t quickSpellOffset = 0x1C45;
static constexpr size_t faceOffset = 0x353;
static constexpr size_t voiceOffset = 0x1BE4;
static constexpr size_t previousVoiceOffset = 0x1BE8;
static constexpr size_t previousFaceOffset = 0x1BEC;
static constexpr size_t recoveryOffset = 0x1BF2;
static constexpr size_t attributesOffset = 0x354;
static constexpr size_t armorClassBonusOffset = 0x370;
static constexpr size_t ageBonusOffset = 0x376;
static constexpr size_t birthYearOffset = 0x1C00;
static constexpr size_t awardsOffset = 0x3C6;
static constexpr size_t playerBitsOffset = 0x1C46;
static_assert(attributesOffset + 7 * 4 == armorClassBonusOffset);
static_assert(nameOffset + nameWidth == biographyOffset);
static_assert(biographyOffset + biographyWidth == classOffset);
static_assert(skillsOffset + 39 * 2 == 0x3C6);
static_assert(awardsOffset + 64 == spellsOffset);
static_assert(playerBitsOffset + 64 == 0x1C86);
static_assert(spellsOffset + 132 == 0x48A);
static_assert(quickSpellOffset < MM8CharacterRecord::byteSize);

std::string_view MM8CharacterRecord::name() const {
    return text(nameOffset, nameWidth);
}

void MM8CharacterRecord::setName(std::string_view name) {
    setText(nameOffset, nameWidth, name);
}

std::string_view MM8CharacterRecord::biography() const {
    return text(biographyOffset, biographyWidth);
}

void MM8CharacterRecord::setBiography(std::string_view biography) {
    setText(biographyOffset, biographyWidth, biography);
}

void MM8CharacterRecord::retainTextTails(const MM8CharacterRecord &source) {
    const auto sourceName = source.name();
    const auto sourceBiography = source.biography();
    if (name() != sourceName || biography() != sourceBiography)
        throw Exception("MM8 text-tail ownership requires equal projected name and biography");
    MM8CharacterRecord staged = *this;
    const auto retain = [&](size_t offset, size_t width, size_t length) {
        const size_t start = offset + length + 1;
        std::memcpy(staged._bytes.data() + start, source._bytes.data() + start, width - length - 1);
    };
    retain(nameOffset, nameWidth, sourceName.size());
    retain(biographyOffset, biographyWidth, sourceBiography.size());
    *this = staged;
}

int64_t MM8CharacterRecord::experience() const {
    return readSignedInteger(experienceOffset, 8);
}

void MM8CharacterRecord::setExperience(int64_t experience) {
    writeInteger(experienceOffset, 8, static_cast<uint64_t>(experience));
}

int32_t MM8CharacterRecord::health() const {
    return static_cast<int32_t>(readSignedInteger(healthOffset, 4));
}

void MM8CharacterRecord::setHealth(int64_t health) {
    if (health < std::numeric_limits<int32_t>::min() || health > std::numeric_limits<int32_t>::max())
        throw Exception("Native MM8 health does not fit its signed32 backing");
    writeInteger(healthOffset, 4, static_cast<uint64_t>(health));
}

int32_t MM8CharacterRecord::mana() const {
    return static_cast<int32_t>(readSignedInteger(manaOffset, 4));
}

void MM8CharacterRecord::setMana(int64_t mana) {
    if (mana < std::numeric_limits<int32_t>::min() || mana > std::numeric_limits<int32_t>::max())
        throw Exception("Native MM8 mana does not fit its signed32 backing");
    writeInteger(manaOffset, 4, static_cast<uint64_t>(mana));
}

uint32_t MM8CharacterRecord::skillPoints() const {
    return static_cast<uint32_t>(readInteger(skillPointsOffset, 4));
}

void MM8CharacterRecord::setSkillPoints(uint64_t points) {
    if (points > std::numeric_limits<uint32_t>::max())
        throw Exception("Native MM8 skill points do not fit their unsigned32 backing");
    writeInteger(skillPointsOffset, 4, points);
}

int MM8CharacterRecord::baseLevel() const {
    return static_cast<int>(readSignedInteger(baseLevelOffset, 2));
}

void MM8CharacterRecord::setBaseLevel(int level) {
    if (level < std::numeric_limits<int16_t>::min() || level > std::numeric_limits<int16_t>::max())
        throw Exception("Native MM8 base level does not fit its signed16 backing");
    writeInteger(baseLevelOffset, 2, static_cast<uint64_t>(level));
}

int MM8CharacterRecord::levelBonus() const {
    return static_cast<int>(readSignedInteger(levelBonusOffset, 2));
}

void MM8CharacterRecord::setLevelBonus(int bonus) {
    if (bonus < std::numeric_limits<int16_t>::min() || bonus > std::numeric_limits<int16_t>::max())
        throw Exception("Native MM8 level bonus does not fit its signed16 backing");
    writeInteger(levelBonusOffset, 2, static_cast<uint64_t>(bonus));
}

static size_t nativeAttributeOffset(Attribute attribute) {
    static constexpr std::array<Attribute, 7> order = {
        ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE,
        ATTRIBUTE_SPEED, ATTRIBUTE_ACCURACY, ATTRIBUTE_LUCK,
    };
    for (size_t i = 0; i < order.size(); ++i)
        if (order[i] == attribute)
            return attributesOffset + 4 * i;
    throw Exception("Attribute has no native MM8 base/bonus stat pair");
}

static void requireSignedWord(int value) {
    if (value < std::numeric_limits<int16_t>::min() || value > std::numeric_limits<int16_t>::max())
        throw Exception("Native MM8 attribute or bonus does not fit its signed16 backing");
}

int MM8CharacterRecord::baseAttribute(Attribute attribute) const {
    return static_cast<int>(readSignedInteger(nativeAttributeOffset(attribute), 2));
}

void MM8CharacterRecord::setBaseAttribute(Attribute attribute, int value) {
    const size_t offset = nativeAttributeOffset(attribute);
    requireSignedWord(value);
    writeInteger(offset, 2, static_cast<uint64_t>(value));
}

int MM8CharacterRecord::attributeBonus(Attribute attribute) const {
    return static_cast<int>(readSignedInteger(nativeAttributeOffset(attribute) + 2, 2));
}

void MM8CharacterRecord::setAttributeBonus(Attribute attribute, int value) {
    const size_t offset = nativeAttributeOffset(attribute) + 2;
    requireSignedWord(value);
    writeInteger(offset, 2, static_cast<uint64_t>(value));
}

int MM8CharacterRecord::armorClassBonus() const {
    return static_cast<int>(readSignedInteger(armorClassBonusOffset, 2));
}

void MM8CharacterRecord::setArmorClassBonus(int value) {
    requireSignedWord(value);
    writeInteger(armorClassBonusOffset, 2, static_cast<uint64_t>(value));
}

int MM8CharacterRecord::ageBonus() const {
    return static_cast<int>(readSignedInteger(ageBonusOffset, 2));
}

void MM8CharacterRecord::setAgeBonus(int value) {
    requireSignedWord(value);
    writeInteger(ageBonusOffset, 2, static_cast<uint64_t>(value));
}

int32_t MM8CharacterRecord::birthYear() const {
    return static_cast<int32_t>(readSignedInteger(birthYearOffset, 4));
}

void MM8CharacterRecord::setBirthYear(int64_t year) {
    if (year < std::numeric_limits<int32_t>::min() || year > std::numeric_limits<int32_t>::max())
        throw Exception("Native MM8 birth year does not fit its signed32 backing");
    writeInteger(birthYearOffset, 4, static_cast<uint64_t>(year));
}

static size_t conditionOffset(int nativeSlot) {
    if (nativeSlot < 0 || nativeSlot >= 20)
        throw Exception("Native MM8 condition slot {} is outside its 20 timestamps", nativeSlot);
    return static_cast<size_t>(nativeSlot) * 8;
}

int64_t MM8CharacterRecord::conditionTicks(int nativeSlot) const {
    return readSignedInteger(conditionOffset(nativeSlot), 8);
}

void MM8CharacterRecord::setConditionTicks(int nativeSlot, int64_t ticks) {
    writeInteger(conditionOffset(nativeSlot), 8, static_cast<uint64_t>(ticks));
}

uint16_t MM8CharacterRecord::recoveryTicks() const {
    return static_cast<uint16_t>(readInteger(recoveryOffset, 2));
}

void MM8CharacterRecord::setRecoveryTicks(uint64_t ticks) {
    if (ticks > std::numeric_limits<uint16_t>::max())
        throw Exception("Native MM8 recovery does not fit its unsigned16 backing");
    writeInteger(recoveryOffset, 2, ticks);
}

int MM8CharacterRecord::face() const {
    return readByte(faceOffset);
}

void MM8CharacterRecord::setFace(int face) {
    if (face < 0 || face > std::numeric_limits<uint8_t>::max())
        throw Exception("Native MM8 face does not fit its byte backing");
    writeByte(faceOffset, face);
}

static void requireSignedDword(int64_t value) {
    if (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max())
        throw Exception("Native MM8 value does not fit its signed32 backing");
}

int32_t MM8CharacterRecord::voice() const {
    return static_cast<int32_t>(readSignedInteger(voiceOffset, 4));
}

void MM8CharacterRecord::setVoice(int64_t voice) {
    requireSignedDword(voice);
    writeInteger(voiceOffset, 4, static_cast<uint64_t>(voice));
}

int32_t MM8CharacterRecord::previousVoice() const {
    return static_cast<int32_t>(readSignedInteger(previousVoiceOffset, 4));
}

void MM8CharacterRecord::setPreviousVoice(int64_t voice) {
    requireSignedDword(voice);
    writeInteger(previousVoiceOffset, 4, static_cast<uint64_t>(voice));
}

int32_t MM8CharacterRecord::previousFace() const {
    return static_cast<int32_t>(readSignedInteger(previousFaceOffset, 4));
}

void MM8CharacterRecord::setPreviousFace(int64_t face) {
    requireSignedDword(face);
    writeInteger(previousFaceOffset, 4, static_cast<uint64_t>(face));
}

Class MM8CharacterRecord::classType() const {
    auto result = mm8::engineClass(readByte(classOffset));
    if (!result)
        throw Exception("Unsupported native MM8 character class {}", readByte(classOffset));
    return *result;
}

void MM8CharacterRecord::setClassType(Class classType) {
    auto native = mm8::nativeClass(classType);
    if (!native)
        throw Exception("Class has no native MM8 character encoding");
    writeByte(classOffset, *native);
}

CombinedSkillValue MM8CharacterRecord::skill(Skill skill) const {
    auto native = mm8::nativeSkill(skill);
    if (!native)
        throw Exception("Skill has no native MM8 character encoding");
    const unsigned int encoded = readWord(skillsOffset + 2 * *native);
    auto [level, mastery] = CombinedSkillValue::fromJoinedUnchecked(encoded);
    if (!CombinedSkillValue::isValid(level, mastery))
        throw Exception("Invalid native MM8 skill encoding {}", encoded);
    const CombinedSkillValue value(level, mastery);
    if (value.joined() != encoded)
        throw Exception("Unsupported native MM8 skill bits {}", encoded);
    return value;
}

void MM8CharacterRecord::setSkill(Skill skill, CombinedSkillValue value) {
    auto native = mm8::nativeSkill(skill);
    if (!native || !CombinedSkillValue::isValid(value.level(), value.mastery()) ||
        value.mastery() < MASTERY_NONE || value.mastery() > MASTERY_GRANDMASTER)
        throw Exception("Skill has no canonical native MM8 character encoding");
    writeWord(skillsOffset + 2 * *native, value.joined());
}

bool MM8CharacterRecord::knowsSpell(SpellId spell) const {
    auto native = mm8::nativeSpellNumber(spell);
    if (!native)
        throw Exception("Spell has no native MM8 character encoding");
    const unsigned int value = readByte(spellsOffset + *native - 1);
    if (value > 1)
        throw Exception("Invalid native MM8 learned-spell byte {}", value);
    return value != 0;
}

void MM8CharacterRecord::setSpellKnown(SpellId spell, bool known) {
    auto native = mm8::nativeSpellNumber(spell);
    if (!native)
        throw Exception("Spell has no native MM8 character encoding");
    writeByte(spellsOffset + *native - 1, known);
}

int MM8CharacterRecord::spellbookPage() const {
    const unsigned int page = readByte(bookOffset);
    if (page >= 12)
        throw Exception("Unsupported native MM8 spellbook page {}", page);
    return page;
}

void MM8CharacterRecord::setSpellbookPage(int page) {
    if (page < 0 || page >= 12)
        throw Exception("Unsupported native MM8 spellbook page {}", page);
    writeByte(bookOffset, page);
}

SpellId MM8CharacterRecord::quickSpell() const {
    const unsigned int native = readByte(quickSpellOffset);
    if (native == 0)
        return SPELL_NONE;
    auto result = mm8::engineSpell(native);
    if (!result)
        throw Exception("Unsupported native MM8 quick spell {}", native);
    return *result;
}

void MM8CharacterRecord::setQuickSpell(SpellId spell) {
    if (spell == SPELL_NONE) {
        writeByte(quickSpellOffset, 0);
        return;
    }
    auto native = mm8::nativeSpellNumber(spell);
    if (!native)
        throw Exception("Spell has no native MM8 quick-spell encoding");
    writeByte(quickSpellOffset, *native);
}

int MM8CharacterRecord::rosterReceiptBit() const {
    const unsigned int value = readWord(receiptOffset);
    return value <= 0x7FFF ? static_cast<int>(value) : static_cast<int>(value) - 0x10000;
}

void MM8CharacterRecord::setRosterReceiptBit(int bit) {
    if (bit < -32768 || bit > 32767)
        throw Exception("MM8 roster receipt does not fit its signed16 backing");
    writeWord(receiptOffset, static_cast<unsigned int>(bit) & 0xFFFF);
}

void MM8CharacterRecord::validateKnownFields() const {
    name();
    biography();
    classType();
    spellbookPage();
    quickSpell();
    for (int native = 0; native < 39; ++native)
        skill(*mm8::engineSkill(native));
    for (int native = 1; native <= 132; ++native) {
        const auto spell = mm8::engineSpell(native);
        if (spell) {
            knowsSpell(*spell);
        } else if (readByte(spellsOffset + native - 1) != 0) {
            throw Exception("Native MM8 character learns an unused spell slot {}", native);
        }
    }
}

static constexpr size_t itemsOffset = 0x4A8;
static constexpr size_t inventoryOffset = 0x1810;
static constexpr size_t equipmentOffset = 0x1C04;
static_assert(itemsOffset + MM8CharacterRecord::nativeItemCount * MM8ItemRecord::byteSize == inventoryOffset);
static_assert(inventoryOffset + MM8CharacterRecord::inventoryCellCount * 4 == 0x1A08);
static_assert(equipmentOffset + MM8CharacterRecord::equipmentLinkCount * 4 == bookOffset);

static size_t checkedIndex(int index, int count) {
    if (index < 0 || index >= count)
        throw Exception("Native MM8 inventory position {} is outside its {} entries", index, count);
    return static_cast<size_t>(index);
}

MM8ItemRecord MM8CharacterRecord::rawItem(int nativeIndex) const {
    const size_t offset = itemsOffset + checkedIndex(nativeIndex, nativeItemCount) * MM8ItemRecord::byteSize;
    MM8ItemRecord result;
    deserialize(Blob::copy(_bytes.data() + offset, MM8ItemRecord::byteSize), &result);
    return result;
}

void MM8CharacterRecord::replaceRawItem(int nativeIndex, const MM8ItemRecord &item) {
    const size_t offset = itemsOffset + checkedIndex(nativeIndex, nativeItemCount) * MM8ItemRecord::byteSize;
    std::memcpy(_bytes.data() + offset, item.bytes().data(), MM8ItemRecord::byteSize);
}

void MM8CharacterRecord::replaceRawItem(int nativeIndex, const Blob &bytes) {
    checkedIndex(nativeIndex, nativeItemCount);
    MM8ItemRecord item;
    deserialize(bytes, &item);
    replaceRawItem(nativeIndex, item);
}

int32_t MM8CharacterRecord::rawInventoryCell(int cell) const {
    const size_t offset = inventoryOffset + checkedIndex(cell, inventoryCellCount) * 4;
    return static_cast<int32_t>(readSignedInteger(offset, 4));
}

void MM8CharacterRecord::setRawInventoryCell(int cell, int64_t value) {
    const size_t offset = inventoryOffset + checkedIndex(cell, inventoryCellCount) * 4;
    requireSignedDword(value);
    writeInteger(offset, 4, static_cast<uint64_t>(value));
}

int32_t MM8CharacterRecord::rawEquipmentLink(int nativeSlot) const {
    const size_t offset = equipmentOffset + checkedIndex(nativeSlot, equipmentLinkCount) * 4;
    return static_cast<int32_t>(readSignedInteger(offset, 4));
}

void MM8CharacterRecord::setRawEquipmentLink(int nativeSlot, int64_t value) {
    const size_t offset = equipmentOffset + checkedIndex(nativeSlot, equipmentLinkCount) * 4;
    requireSignedDword(value);
    writeInteger(offset, 4, static_cast<uint64_t>(value));
}

uint64_t MM8CharacterRecord::readInteger(size_t offset, size_t width) const {
    uint64_t value = 0;
    for (size_t i = 0; i < width; ++i)
        value |= static_cast<uint64_t>(readByte(offset + i)) << (8 * i);
    return value;
}

int64_t MM8CharacterRecord::readSignedInteger(size_t offset, size_t width) const {
    const uint64_t value = readInteger(offset, width);
    if (width == 8) {
        if (value <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
            return static_cast<int64_t>(value);
        return -1 - static_cast<int64_t>(~value);
    }
    const uint64_t signBit = uint64_t{1} << (8 * width - 1);
    return value < signBit ? static_cast<int64_t>(value) : static_cast<int64_t>(value) - static_cast<int64_t>(signBit * 2);
}

void MM8CharacterRecord::writeInteger(size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        writeByte(offset + i, static_cast<unsigned int>((value >> (8 * i)) & 0xFF));
}

unsigned int MM8CharacterRecord::readByte(size_t offset) const {
    return std::to_integer<unsigned int>(_bytes[offset]);
}

unsigned int MM8CharacterRecord::readWord(size_t offset) const {
    return readByte(offset) | (readByte(offset + 1) << 8);
}

void MM8CharacterRecord::writeByte(size_t offset, unsigned int value) {
    _bytes[offset] = static_cast<std::byte>(value);
}

void MM8CharacterRecord::writeWord(size_t offset, unsigned int value) {
    writeByte(offset, value & 0xFF);
    writeByte(offset + 1, (value >> 8) & 0xFF);
}

std::string_view MM8CharacterRecord::text(size_t offset, size_t width) const {
    const char *data = reinterpret_cast<const char *>(_bytes.data() + offset);
    const void *terminator = std::memchr(data, '\0', width);
    if (!terminator)
        throw Exception("Native MM8 character text lacks a terminator in {} bytes", width);
    return std::string_view(data, static_cast<const char *>(terminator) - data);
}

void MM8CharacterRecord::setText(size_t offset, size_t width, std::string_view value) {
    if (value.size() >= width || value.find('\0') != std::string_view::npos)
        throw Exception("Native MM8 character text does not fit its {}-byte field", width);
    // memmove allows assigning a substring returned by this record's own text getter.
    if (!value.empty())
        std::memmove(_bytes.data() + offset, value.data(), value.size());
    _bytes[offset + value.size()] = std::byte{0};
}

static void requireBitmapId(int id) {
    if (id < 1 || id > 512)
        throw Exception("Native MM8 character bitmap ID {} is outside1..512", id);
}

bool MM8CharacterRecord::bitmapBit(size_t offset, int id) const {
    requireBitmapId(id);
    return readByte(offset + (id - 1) / 8) & (0x80u >> ((id - 1) % 8));
}

void MM8CharacterRecord::setBitmapBit(size_t offset, int id, bool value) {
    requireBitmapId(id);
    const size_t byte = offset + (id - 1) / 8;
    const unsigned int mask = 0x80u >> ((id - 1) % 8);
    const unsigned int current = readByte(byte);
    writeByte(byte, value ? current | mask : current & ~mask);
}

bool MM8CharacterRecord::awardBit(int id) const { return bitmapBit(awardsOffset, id); }
void MM8CharacterRecord::setAwardBit(int id, bool value) { setBitmapBit(awardsOffset, id, value); }
bool MM8CharacterRecord::playerEventBit(int id) const { return bitmapBit(playerBitsOffset, id); }
void MM8CharacterRecord::setPlayerEventBit(int id, bool value) { setBitmapBit(playerBitsOffset, id, value); }

void deserialize(const Blob &src, MM8CharacterRecord *dst) {
    if (src.size() != MM8CharacterRecord::byteSize)
        throw Exception("Native MM8 character record needs {} bytes, got {}", MM8CharacterRecord::byteSize, src.size());
    MM8CharacterRecord staged;
    std::memcpy(staged._bytes.data(), src.data(), staged._bytes.size());
    *dst = staged;
}

void serialize(const MM8CharacterRecord &src, Blob *dst) {
    *dst = Blob::copy(src._bytes.data(), src._bytes.size());
}
