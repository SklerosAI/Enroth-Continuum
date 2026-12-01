#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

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

    /**
     * Checks audited typed values, including all 39 skill and 132 learned-spell positions. A learned spell in an
     * unused native slot is refused. This checks neither opaque fields nor cross-character/session invariants.
     */
    void validateKnownFields() const;

 private:
    friend void deserialize(const Blob &src, MM8CharacterRecord *dst);
    friend void serialize(const MM8CharacterRecord &src, Blob *dst);
    unsigned int readByte(size_t offset) const;
    unsigned int readWord(size_t offset) const;
    void writeByte(size_t offset, unsigned int value);
    void writeWord(size_t offset, unsigned int value);
    std::string_view text(size_t offset, size_t width) const;
    void setText(size_t offset, size_t width, std::string_view value);

 private:
    std::array<std::byte, byteSize> _bytes{};
};
static_assert(sizeof(MM8CharacterRecord) == MM8CharacterRecord::byteSize);

/** Accepts exactly one record without interpreting or normalizing any byte. Failure leaves dst unchanged. */
void deserialize(const Blob &src, MM8CharacterRecord *dst);
void serialize(const MM8CharacterRecord &src, Blob *dst);
