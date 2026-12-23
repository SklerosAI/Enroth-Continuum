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

#include "Engine/Data/HouseEnums.h"
#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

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

/** An Adventurer's Inn as the player stands in it. MM8 scripts open the same Inn house from more than one map. */
struct RecruitVenue {
    HouseId house = HOUSE_INVALID;
    std::string map; // Lowercase map file name, as in MapStats.
    bool operator==(const RecruitVenue &) const = default;
};

/** Typed local defaults for a NEW instance; they never replace a retained character on load or rehire. */
struct CustomRecruitDefinition {
    RecruitIdentity identity;
    std::string name;
    std::string biography;
    Class classType = CLASS_MM8_KNIGHT; // Native wire shadow; never the rules source for a registered form.
    std::optional<ClassFormRef> classForm;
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
    std::vector<ItemId> startingItems; // Placed identified in the pack, in this order.
    std::optional<int> requiredQuestBit;
    std::optional<RecruitVenue> placement; // Absent means every Adventurer's Inn.
    std::optional<AppearanceRef> appearance; // Registered look for `portrait`. Without that art the native face is used.
    std::vector<uint32_t> compatibleVersions; // Earlier versions whose saved characters load as this version.
};

/**
 * @param definition                    Current recruit definition.
 * @param savedVersion                  Definition version a save recorded for one of its characters.
 * @return                              Whether a character saved with `savedVersion` loads with `definition`.
 */
bool acceptsSavedRecruitVersion(const CustomRecruitDefinition &definition, uint32_t savedVersion);

/**
 * Placement check for an offer that has not been hired yet. Like the quest bit, it no longer applies after the
 * first hire, so a dismissed recruit returns to every Inn.
 *
 * @param definition                    Recruit definition.
 * @param venue                         Inn the party stands in.
 * @return                              Whether the definition is offered at `venue`.
 */
bool isRecruitOfferedAt(const CustomRecruitDefinition &definition, const RecruitVenue &venue);

/** Definition identity and live instance identity are separate; a manifest position never supplies either. */
struct CustomRecruitInstance {
    std::string instanceId;
    std::string definitionId;
    uint32_t definitionVersion = 1;
};

/** One copied mechanics source for a NEW body. Empty rules are valid only with an absent/empty recruit provider. */
struct CustomRecruitRules {
    std::optional<ClassFormCatalog> classForms;
    std::optional<AppearanceCatalog> appearances;
    std::optional<EnhancedMinotaurPath> enhancedMinotaurDefaultPath; // Path a native Minotaur definition takes while Enhanced Minotaur is on.
    int initialYear = 1172;
};

/** Recruits compiled into an enabled option. Their IDs use the `enroth` namespace, which recruits.json cannot use. */
struct CustomRecruitBuiltins {
    std::vector<CustomRecruitDefinition> definitions;
    std::vector<CustomRecruitInstance> instances;
};

/** Whether a definition or instance ID is in the namespace reserved for builtins. */
bool isBuiltinRecruitId(std::string_view id);

struct CustomRecruitDependencies {
    bool dragoon = false;
    bool enhancedMinotaur = false;
    bool appearance = false;

    bool any() const { return dragoon || enhancedMinotaur || appearance; }
};

/** Copied, validated external definitions and factory rules; no mutable runtime Character store. */
class CustomRecruitCatalog {
 public:
    CustomRecruitCatalog() = default;
    CustomRecruitCatalog(std::span<const CustomRecruitDefinition> definitions, std::span<const CustomRecruitInstance> instances,
                         const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules, CustomRecruitDependencies missing = {});
    std::vector<CustomRecruitDefinition> definitions() const;
    const std::vector<CustomRecruitInstance> &instances() const { return _instances; }
    const CustomRecruitDependencies &missingDependencies() const { return _missingDependencies; }
    std::optional<CustomRecruitDefinition> findDefinition(std::string_view id) const;
    MM8CharacterRecord initialBody(std::string_view definitionId) const;
    /** Explicit NEW-instance factory at the checked campaign year; never an imported-body fallback. */
    MM8CharacterRecord freshBodyAtYear(std::string_view definitionId, int currentYear) const;
    int initialYear() const { return _rules.initialYear; }
    /** The definition's registered look, or nothing when it has none or the selected providers lack it. */
    std::optional<RecruitAppearance> recruitAppearance(std::string_view definitionId) const;

 private:
    std::map<std::string, CustomRecruitDefinition, std::less<>> _definitions;
    std::map<std::string, RecruitAppearance, std::less<>> _appearances;
    CustomRecruitRules _rules;
    std::optional<MM8InventoryContext> _inventory;
    std::vector<CustomRecruitInstance> _instances;
    CustomRecruitDependencies _missingDependencies;
};

/** Validate the complete actual1172 new-game batch without changing any live owner or consuming RNG. */
void validateCustomRecruitNewGame(const CustomRecruitCatalog &catalog, const MM8ExtendedCharacterContext &context);

/** Strict versioned JSON with checked native shadows, optional classForm{id,version}, and explicit starting equipment. */
CustomRecruitCatalog parseCustomRecruitCatalog(const Blob &manifest, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules);
/**
 * Missing manifest and no builtins mean an empty catalog. Malformed present files refuse, never silently disable their
 * instances. Builtins are validated together with the file's definitions, so a clash refuses the whole catalog.
 * A file definition whose class form belongs to a built-in option that is off is left out with a warning, together
 * with its instances.
 */
CustomRecruitCatalog loadCustomRecruitCatalog(const FileSystem &files, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules,
                                              const CustomRecruitBuiltins &builtins = {});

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
