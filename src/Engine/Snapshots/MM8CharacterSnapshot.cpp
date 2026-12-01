#include "MM8CharacterSnapshot.h"

#include <limits>
#include <type_traits>
#include <utility>

#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

#include "Utility/Exception.h"

static_assert(std::is_nothrow_move_assignable_v<Character>);

static void requireRuntimeRepresentation(const MM8CharacterRecord &record) {
    record.validateKnownFields();
    if (record.experience() < 0)
        throw Exception("Native MM8 experience cannot be represented by unsigned runtime experience");
    if (record.baseLevel() < 0)
        throw Exception("Native MM8 base level cannot be represented by unsigned runtime level");
    if (record.skillPoints() > static_cast<uint32_t>(std::numeric_limits<int>::max()))
        throw Exception("Native MM8 skill points exceed runtime signed skill-point capacity");
}

static void requireNativeLearnedState(const Character &character) {
    for (Skill skill : character.pActiveSkills.indices()) {
        if (mm8::nativeSkill(skill))
            continue;
        const CombinedSkillValue value = character.pActiveSkills[skill];
        if (skill == SKILL_CLUB || skill == SKILL_MISC) {
            if (value != CombinedSkillValue::novice())
                throw Exception("MM8 hidden runtime skills must retain their derived novice value");
        } else if (value != CombinedSkillValue::none()) {
            throw Exception("A learned runtime skill has no native MM8 encoding");
        }
    }
    for (SpellId spell : character.bHaveSpell.indices())
        if (character.bHaveSpell[spell] && !mm8::nativeSpellNumber(spell))
            throw Exception("A learned runtime spell has no native MM8 encoding");
}

void applyMM8CharacterProgression(const MM8CharacterRecord &src, Character *dst) {
    requireRuntimeRepresentation(src);
    Character staged = *dst;
    staged.name = src.name();
    staged.mm8Biography = src.biography();
    staged.mm8RosterReceiptBit = src.rosterReceiptBit();
    staged.classType = src.classType();
    staged.experience = static_cast<uint64_t>(src.experience());
    staged.health = src.health();
    staged.mana = src.mana();
    staged.uSkillPoints = static_cast<int>(src.skillPoints());
    staged.uLevel = static_cast<uint16_t>(src.baseLevel());
    staged.sLevelModifier = static_cast<int16_t>(src.levelBonus());
    staged.pActiveSkills.fill(CombinedSkillValue::none());
    staged.mm8ActiveSkills.fill(CombinedSkillValue::none());
    staged.pActiveSkills[SKILL_CLUB] = CombinedSkillValue::novice();
    staged.pActiveSkills[SKILL_MISC] = CombinedSkillValue::novice();
    for (int native = 0; native < 39; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        staged.setSkillValue(skill, src.skill(skill));
    }
    staged.bHaveSpell.fill(false);
    staged.mm8KnownSpells.fill(false);
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native))
            staged.setSpellKnown(*spell, src.knowsSpell(*spell));
    staged.mm8SpellbookPage = src.spellbookPage();
    staged.uQuickSpell = src.quickSpell();
    *dst = std::move(staged);
}

void captureMM8CharacterProgression(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst) {
    requireRuntimeRepresentation(backing);
    requireNativeLearnedState(src);
    if (src.experience > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        throw Exception("Runtime MM8 experience exceeds native signed64 capacity");
    if (src.uSkillPoints < 0)
        throw Exception("Runtime MM8 skill points cannot be represented by unsigned native points");
    MM8CharacterRecord staged = backing;
    staged.setName(src.name);
    staged.setBiography(src.mm8Biography);
    staged.setRosterReceiptBit(src.mm8RosterReceiptBit);
    staged.setClassType(src.classType);
    staged.setExperience(static_cast<int64_t>(src.experience));
    staged.setHealth(src.health);
    staged.setMana(src.mana);
    staged.setSkillPoints(static_cast<uint64_t>(src.uSkillPoints));
    staged.setBaseLevel(src.uLevel);
    staged.setLevelBonus(src.sLevelModifier);
    for (int native = 0; native < 39; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        staged.setSkill(skill, src.getSkillValue(skill));
    }
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native))
            staged.setSpellKnown(*spell, src.knowsSpell(*spell));
    staged.setSpellbookPage(src.mm8SpellbookPage);
    staged.setQuickSpell(src.uQuickSpell);
    *dst = staged;
}

void applyMM8CharacterAttributes(const MM8CharacterRecord &src, Character *dst) {
    Character staged = *dst;
    for (Attribute attribute : allStatAttributes()) {
        staged._stats[attribute] = src.baseAttribute(attribute);
        staged._statBonuses[attribute] = src.attributeBonus(attribute);
    }
    staged.sACModifier = static_cast<int16_t>(src.armorClassBonus());
    staged.sAgeModifier = static_cast<int16_t>(src.ageBonus());
    staged.uBirthYear = src.birthYear();
    *dst = std::move(staged);
}

void captureMM8CharacterAttributes(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst) {
    MM8CharacterRecord staged = backing;
    for (Attribute attribute : allStatAttributes()) {
        staged.setBaseAttribute(attribute, src._stats[attribute]);
        staged.setAttributeBonus(attribute, src._statBonuses[attribute]);
    }
    staged.setArmorClassBonus(src.sACModifier);
    staged.setAgeBonus(src.sAgeModifier);
    staged.setBirthYear(src.uBirthYear);
    *dst = staged;
}
