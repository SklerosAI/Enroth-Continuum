#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Spells/SpellEnums.h"

class Blob;

/**
 * A lossless native MM8 character record. Only independently audited fields have typed accessors.
 * Raw read/write preserves even unsupported field encodings. Typed inspection and mutation validate their values.
 * This is not a runtime Character, a complete party codec or permission to load or write a session save.
 */
class MM8CharacterRecord {
 public:
    static constexpr size_t byteSize = 7464;

    std::span<const std::byte, byteSize> bytes() const { return _bytes; }

    /** Text access requires a terminator. Nonzero bytes after the terminator remain untouched. */
    std::string_view name() const;
    void setName(std::string_view name);
    std::string_view biography() const;
    void setBiography(std::string_view biography);

    /** Equal projected text only. Retain bytes after each validated NUL without changing prefixes or other fields. */
    void retainTextTails(const MM8CharacterRecord &source);

    /** Audited scalar backing. Native gameplay/new-game restrictions belong to a later runtime adapter. */
    int64_t experience() const;
    void setExperience(int64_t experience);
    int32_t health() const;
    void setHealth(int64_t health);
    int32_t mana() const;
    void setMana(int64_t mana);
    uint32_t skillPoints() const;
    void setSkillPoints(uint64_t points);
    int baseLevel() const;
    void setBaseLevel(int level);
    int levelBonus() const;
    void setLevelBonus(int bonus);

    /** The seven native base/bonus attributes have signed16 backing, with Speed before Accuracy. */
    int baseAttribute(Attribute attribute) const;
    void setBaseAttribute(Attribute attribute, int value);
    int attributeBonus(Attribute attribute) const;
    void setAttributeBonus(Attribute attribute, int value);
    int armorClassBonus() const;
    void setArmorClassBonus(int value);
    int ageBonus() const;
    void setAgeBonus(int value);
    int32_t birthYear() const;
    void setBirthYear(int64_t year);

    /** Raw signed condition timestamps, including the two slots without supported runtime meanings. */
    int64_t conditionTicks(int nativeSlot) const;
    void setConditionTicks(int nativeSlot, int64_t ticks);
    uint16_t recoveryTicks() const;
    void setRecoveryTicks(uint64_t ticks);

    /** Raw appearance backing. Runtime face/voice support and derived sex require explicit MM8 portrait rules. */
    int face() const;
    void setFace(int face);
    int32_t voice() const;
    void setVoice(int64_t voice);
    int32_t previousVoice() const;
    void setPreviousVoice(int64_t voice);
    int32_t previousFace() const;
    void setPreviousFace(int64_t face);

    Class classType() const;
    void setClassType(Class classType);
    CombinedSkillValue skill(Skill skill) const;
    void setSkill(Skill skill, CombinedSkillValue value);
    bool knowsSpell(SpellId spell) const;
    void setSpellKnown(SpellId spell, bool known);
    int spellbookPage() const;
    void setSpellbookPage(int page);
    SpellId quickSpell() const;
    void setQuickSpell(SpellId spell);

    /** Raw signed16 value. Native initialization uses 400 + roster index, later meanings remain unproven. */
    int rosterReceiptBit() const;
    void setRosterReceiptBit(int bit);

    /** Native numeric IDs1..512, MSB-first within each byte. These do not assign MM7 award meanings. */
    bool awardBit(int id) const;
    void setAwardBit(int id, bool value);
    bool playerEventBit(int id) const;
    void setPlayerEventBit(int id, bool value);

    static constexpr int nativeItemCount = 138;
    static constexpr int ordinaryItemCount = 126;
    static constexpr int inventoryCellCount = 126;
    static constexpr int equipmentLinkCount = 16;

    /**
     * Raw physical storage, including twelve extra records outside the ordinary allocator's 126 slots.
     * Access does not validate item/link semantics. The inventory projection owns validated extra links/reserves.
     */
    MM8ItemRecord rawItem(int nativeIndex) const;
    void replaceRawItem(int nativeIndex, const MM8ItemRecord &item);
    void replaceRawItem(int nativeIndex, const Blob &bytes);
    int32_t rawInventoryCell(int cell) const;
    void setRawInventoryCell(int cell, int64_t value);
    int32_t rawEquipmentLink(int nativeSlot) const;
    void setRawEquipmentLink(int nativeSlot, int64_t value);

    /**
     * Checks audited typed values, including all 39 skill and 132 learned-spell positions. A learned spell in an
     * unused native slot is refused. This checks neither opaque fields nor cross-character/session invariants.
     */
    void validateKnownFields() const;

 private:
    friend void deserialize(const Blob &src, MM8CharacterRecord *dst);
    friend void serialize(const MM8CharacterRecord &src, Blob *dst);
    uint64_t readInteger(size_t offset, size_t width) const;
    int64_t readSignedInteger(size_t offset, size_t width) const;
    void writeInteger(size_t offset, size_t width, uint64_t value);
    unsigned int readByte(size_t offset) const;
    unsigned int readWord(size_t offset) const;
    void writeByte(size_t offset, unsigned int value);
    void writeWord(size_t offset, unsigned int value);
    std::string_view text(size_t offset, size_t width) const;
    void setText(size_t offset, size_t width, std::string_view value);
    bool bitmapBit(size_t offset, int id) const;
    void setBitmapBit(size_t offset, int id, bool value);

 private:
    std::array<std::byte, byteSize> _bytes{};
};
static_assert(sizeof(MM8CharacterRecord) == MM8CharacterRecord::byteSize);

/** Accepts exactly one record without interpreting or normalizing any byte. Failure leaves dst unchanged. */
void deserialize(const Blob &src, MM8CharacterRecord *dst);
void serialize(const MM8CharacterRecord &src, Blob *dst);
