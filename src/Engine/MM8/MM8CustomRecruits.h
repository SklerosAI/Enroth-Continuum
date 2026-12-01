#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8CombatRules.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"

class Blob;
class Character;
class FileSystem;
struct MM8ExtendedCharacterContext;
struct MM8ExtendedCharacter;

namespace mm8 {

inline constexpr std::string_view customRecruitManifestPath = "mods/mm8/recruits.json";

struct CustomRecruitSkill {
    Skill skill;
    CombinedSkillValue value;
};

/** Typed local defaults for a NEW instance; they never replace a retained character on load or rehire. */
struct CustomRecruitDefinition {
    RecruitIdentity identity;
    std::string name;
    std::string biography;
    Class classType = CLASS_MM8_KNIGHT;
    int portrait = 0;
    int voice = 0;
    int level = 1;
    int birthYear = 1156;
    int64_t experience = 0;
    uint32_t skillPoints = 0;
    // Native MM8 stat order: Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck.
    std::array<int, 7> stats = {10, 10, 10, 10, 10, 10, 10};
    std::vector<CustomRecruitSkill> skills;
    std::vector<SpellId> spells;
    std::optional<int> health;
    std::optional<int> mana;
    int hireCost = 0;
    std::optional<int> requiredQuestBit;
};

/** Definition identity and live instance identity are separate; a manifest position never supplies either. */
struct CustomRecruitInstance {
    std::string instanceId;
    std::string definitionId;
    uint32_t definitionVersion = 1;
};

/** Copied native rules for a fully rested initial body; no live engine, hired NPCs, items or RNG are consulted. */
struct CustomRecruitRules {
    ClassRules classes;
    CombatRules combat;
    std::array<int, kSkillCount> effectiveSkillCaps = {}; // Native skill order; copied from selected runtime rules.
    int initialYear = 1172;
};

/** Copied, validated external definitions and immutable fresh templates; no mutable runtime Character store. */
class CustomRecruitCatalog {
 public:
    CustomRecruitCatalog() = default;
    CustomRecruitCatalog(std::span<const CustomRecruitDefinition> definitions, std::span<const CustomRecruitInstance> instances,
                         const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules);
    std::vector<CustomRecruitDefinition> definitions() const;
    const std::vector<CustomRecruitInstance> &instances() const { return _instances; }
    std::optional<CustomRecruitDefinition> findDefinition(std::string_view id) const;
    MM8CharacterRecord initialBody(std::string_view definitionId) const;
    /** Explicit NEW-instance factory at the checked campaign year; never an imported-body fallback. */
    MM8CharacterRecord freshBodyAtYear(std::string_view definitionId, int currentYear) const;
    int initialYear() const { return _rules.initialYear; }

 private:
    std::map<std::string, CustomRecruitDefinition, std::less<>> _definitions;
    CustomRecruitRules _rules;
    std::vector<CustomRecruitInstance> _instances;
};

/** Validate the complete actual1172 new-game batch without changing any live owner or consuming RNG. */
void validateCustomRecruitNewGame(const CustomRecruitCatalog &catalog, const MM8ExtendedCharacterContext &context);

/** Strict versioned JSON with native-compatible existing classes/portraits and an explicit empty equipment policy. */
CustomRecruitCatalog parseCustomRecruitCatalog(const Blob &manifest, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules);
/** Missing manifest means an empty catalog; malformed present files refuse, never silently disable their instances. */
CustomRecruitCatalog loadCustomRecruitCatalog(const FileSystem &files, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules);

struct StagedCustomRecruit {
    std::unique_ptr<Character> character;
    std::unique_ptr<MM8ExtendedCharacter> backing;
    StagedCustomRecruit();
    ~StagedCustomRecruit();
    StagedCustomRecruit(StagedCustomRecruit &&) noexcept;
    StagedCustomRecruit &operator=(StagedCustomRecruit &&) noexcept;
};

/** Creates one normal retained body plus its explicit fresh backing, for the parent's atomic roster admission. */
StagedCustomRecruit makeCustomRecruit(const CustomRecruitCatalog &catalog, const MM8ForkCharacterBinding &binding,
                                     const MM8ExtendedCharacterContext &context);
StagedCustomRecruit makeCustomRecruitAtYear(const CustomRecruitCatalog &catalog, const MM8ForkCharacterBinding &binding,
                                           const MM8ExtendedCharacterContext &context, int currentYear);

} // namespace mm8
