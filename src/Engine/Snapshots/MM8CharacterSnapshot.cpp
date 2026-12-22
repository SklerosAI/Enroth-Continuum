#include "MM8CharacterSnapshot.h"

#include <array>
#include <limits>
#include <type_traits>
#include <utility>

#include "Engine/MM8/MM8Portraits.h"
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
    staged.mm8ClassForm.reset(); // Required identity owners attach after native body projection.
    staged.mm8Appearance.reset();
    staged.mm8PreviousAppearance.reset();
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
    if (src.mm8ClassForm || src.mm8Appearance || src.mm8PreviousAppearance)
        throw Exception("Native MM8 character capture requires a complete class-form owner before preserving registered identity");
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

static constexpr std::array<Condition, 18> nativeConditions = {
    CONDITION_CURSED, CONDITION_WEAK, CONDITION_SLEEP, CONDITION_FEAR, CONDITION_DRUNK, CONDITION_INSANE,
    CONDITION_POISON_WEAK, CONDITION_DISEASE_WEAK, CONDITION_POISON_MEDIUM, CONDITION_DISEASE_MEDIUM,
    CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
    CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED, CONDITION_ZOMBIE,
};

static void requireNativeConditions(const MM8CharacterRecord &record) {
    for (int slot = 0; slot < 18; ++slot)
        if (record.conditionTicks(slot) < 0)
            throw Exception("Negative native MM8 condition timestamps have no equivalent runtime active state");
    if (record.conditionTicks(18) != 0 || record.conditionTicks(19) != 0)
        throw Exception("Native MM8 condition slots 18 and 19 have no supported runtime meaning");
}

void applyMM8CharacterConditions(const MM8CharacterRecord &src, Character *dst) {
    requireNativeConditions(src);
    Character staged = *dst;
    staged.conditions.resetAll();
    for (size_t slot = 0; slot < nativeConditions.size(); ++slot)
        staged.conditions.set(nativeConditions[slot], Time::fromTicks(src.conditionTicks(slot)));
    *dst = std::move(staged);
}

void captureMM8CharacterConditions(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst) {
    requireNativeConditions(backing);
    if (src.conditions.get(CONDITION_GOOD).ticks() != 0)
        throw Exception("Runtime Good is a virtual state, not a native MM8 timestamp condition");
    MM8CharacterRecord staged = backing;
    for (size_t slot = 0; slot < nativeConditions.size(); ++slot) {
        const int64_t ticks = src.conditions.get(nativeConditions[slot]).ticks();
        if (ticks < 0)
            throw Exception("Negative runtime condition timestamps cannot retain native MM8 active semantics");
        staged.setConditionTicks(slot, ticks);
    }
    *dst = staged;
}

static Sex nativeAppearanceSex(const MM8CharacterRecord &record, const mm8::PortraitRules &rules) {
    for (int face : {record.face(), record.previousFace()})
        if (face < 0 || face >= static_cast<int>(rules.stems.size()) || rules.stems[face].empty())
            throw Exception("Native MM8 face {} has no supported portrait art", face);
    for (int voice : {record.voice(), record.previousVoice()}) {
        // Native speech tables have additional columns, but the current runtime sex lookup covers only 28 voices.
        if (voice < 0 || voice >= static_cast<int>(rules.sexes.size()) ||
            (rules.sexes[voice] != SEX_MALE && rules.sexes[voice] != SEX_FEMALE))
            throw Exception("Native MM8 voice {} has no supported runtime dispatch", voice);
    }
    // Native GetSex defaults to the current face. Beyond its 28-entry dispatch, it returns male.
    const Sex sex = record.face() < static_cast<int>(rules.sexes.size()) ? rules.sexes[record.face()] : SEX_MALE;
    if (sex != SEX_MALE && sex != SEX_FEMALE)
        throw Exception("Native MM8 face has an unsupported derived sex");
    return sex;
}

void applyMM8CharacterAppearance(const MM8CharacterRecord &src, const mm8::PortraitRules &rules, Character *dst) {
    const Sex sex = nativeAppearanceSex(src, rules);
    Character staged = *dst;
    staged.mm8Appearance.reset();
    staged.mm8PreviousAppearance.reset();
    staged.uCurrentFace = static_cast<uint8_t>(src.face());
    staged.uVoiceID = src.voice();
    staged.uPrevVoiceID = src.previousVoice();
    staged.uPrevFace = src.previousFace();
    staged.uSex = sex;
    *dst = std::move(staged);
}

void captureMM8CharacterAppearance(const Character &src, const MM8CharacterRecord &backing,
                                  const mm8::PortraitRules &rules, MM8CharacterRecord *dst) {
    if (src.mm8Appearance || src.mm8PreviousAppearance)
        throw Exception("Native MM8 appearance capture requires its complete versioned appearance owner");
    nativeAppearanceSex(backing, rules);
    MM8CharacterRecord staged = backing;
    staged.setFace(src.uCurrentFace);
    staged.setVoice(src.uVoiceID);
    staged.setPreviousVoice(src.uPrevVoiceID);
    staged.setPreviousFace(src.uPrevFace);
    if (nativeAppearanceSex(staged, rules) != src.uSex)
        throw Exception("Runtime MM8 sex is inconsistent with native face-derived identity");
    *dst = staged;
}

void applyMM8CharacterRecovery(const MM8CharacterRecord &src, Character *dst) {
    Character staged = *dst;
    staged.timeToRecovery = Duration::fromTicks(src.recoveryTicks());
    *dst = std::move(staged);
}

void captureMM8CharacterRecovery(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst) {
    const int64_t ticks = src.timeToRecovery.ticks();
    if (ticks < 0 || ticks > std::numeric_limits<uint16_t>::max())
        throw Exception("Runtime MM8 recovery is outside native unsigned16 ticks");
    MM8CharacterRecord staged = backing;
    staged.setRecoveryTicks(static_cast<uint64_t>(ticks));
    *dst = staged;
}

void applyMM8CharacterFlags(const MM8CharacterRecord &src, Character *dst) {
    static_assert(std::to_underlying(AWARD_FIRST) == 1 && std::to_underlying(AWARD_LAST) == 512);
    Character staged = *dst;
    for (int id = 1; id <= 512; ++id) {
        staged._achievedAwardsBits.set(static_cast<AwardId>(id), src.awardBit(id));
        staged._characterEventBits.set(id, id >= 45 && id <= 51 ? false : src.playerEventBit(id)); // TEMP red.
    }
    *dst = std::move(staged);
}

void captureMM8CharacterFlags(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst) {
    MM8CharacterRecord staged = backing;
    for (int id = 1; id <= 512; ++id) {
        staged.setAwardBit(id, src._achievedAwardsBits[static_cast<AwardId>(id)]);
        staged.setPlayerEventBit(id, src._characterEventBits[id]);
    }
    *dst = std::move(staged);
}
