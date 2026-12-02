#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8CombatRules.h"

namespace mm8 {

/** Stable registered form identity. This is neither a recruit definition nor a numeric Class enum value. */
struct ClassFormRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const ClassFormRef &) const = default;
};

/** Null form explicitly means native identity0..15; a registered form declares its separate native wire shadow. */
struct ClassFormIdentity {
    int nativeShadow = 0;
    std::optional<ClassFormRef> form;
    bool operator==(const ClassFormIdentity &) const = default;
};

/** Same stable namespaced grammar as recruit keys, but a separate identity domain; mm8 is reserved. */
bool isValidClassFormRef(const ClassFormRef &form) noexcept;

inline constexpr int kClassFormResistanceCount = 7; // Fire, Air, Water, Earth, Spirit, Mind, Body.
inline constexpr std::array<int, 8> kClassRestrictedArtifacts = {504, 508, 514, 515, 516, 521, 529, 532};

enum class ClassHighResistancePolicy {
    CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS,
    CLASS_HIGH_RESISTANCE_NEGATE_AT_65000,
};

enum class ClassPrimaryAttackPolicy {
    CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON,
    CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED,
};

/** Pages/known spells remain learned state; native racial mastery rewards are skill-based, never shadow-based. */
enum class ClassSpellAccessPolicy {
    CLASS_SPELL_ACCESS_NATIVE_LEARNED_STATE,
};

/**
 * Complete class-specific rules in the existing native vocabulary. No executable callbacks or shadow inheritance.
 * Appearance shape/body fitting is a separate owner; this class policy never grants permission to wear by itself.
 */
struct ClassFormRules {
    std::string name;
    std::string description;
    int hpBase = 0;
    int hpPerLevel = 0;
    int spBase = 0;
    int spPerLevel = 0;
    ManaAttribute manaAttribute = ManaAttribute::None;
    std::array<StartingStat, kStatCount> startingStats = {};
    std::array<int, kSkillCount> startingSkills = {}; // Native codes0 unavailable,1 optional,2 given.
    std::array<int, kSkillCount> masteryCaps = {};
    std::array<int, kSkillCount> effectiveRankCaps = {};
    int trainingFactor = 1;
    std::array<bool, kClassRestrictedArtifacts.size()> allowedRestrictedArtifacts = {};
    std::array<int, kClassFormResistanceCount> resistanceAdditions = {};
    uint8_t resistance65000Mask = 0; // Getter sentinel, independently of incoming-damage policy.
    ClassHighResistancePolicy highResistance = ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS;
    ClassPrimaryAttackPolicy primaryAttack = ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON;
    ClassSpellAccessPolicy spellAccess = ClassSpellAccessPolicy::CLASS_SPELL_ACCESS_NATIVE_LEARNED_STATE;
};

enum class ClassPromotionVitalsPolicy {
    CLASS_PROMOTION_VITALS_PRESERVE_CURRENT,
};

struct ClassFormPromotion {
    ClassFormIdentity target;
    ClassPromotionVitalsPolicy vitals = ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT;
    bool operator==(const ClassFormPromotion &) const = default;
};

struct ClassFormDefinition {
    ClassFormIdentity identity;
    ClassFormRules rules;
    std::vector<ClassFormPromotion> promotions; // Explicit native or registered targets; no custom pair arithmetic.
};
using ResolvedClassForm = ClassFormDefinition;

/** All inputs are copied. Global combat tables occur once per catalog, not once per form. */
struct ClassFormNativeContext {
    ClassRules classes;
    CombatRules combat;
    std::array<int, kSkillCount> effectiveRankCaps = {};
    std::array<std::string, kClassCount> names;
    std::array<std::string, kClassCount> descriptions;
};

/**
 * Detached immutable catalog only. This does not enable registration in the live resource bundle, manifests or UI.
 * Native16 identities/rules are materialized from copied selected inputs and the audited native policy backend.
 * Extra definitions must all be registered identities; validate the complete promotion graph before publication.
 * Const rule references are borrowed for the catalog's lifetime. Queue/save identities by value, never by pointer.
 */
class ClassFormCatalog {
 public:
    ClassFormCatalog(GameTitle title, const ClassFormNativeContext &native, std::span<const ClassFormDefinition> definitions);
    const ResolvedClassForm &resolve(int nativeShadow, const std::optional<ClassFormRef> &form = std::nullopt) const &;
    const ResolvedClassForm &resolve(int nativeShadow, const std::optional<ClassFormRef> &form = std::nullopt) const && = delete;
    std::span<const ResolvedClassForm> nativeForms() const &;
    std::span<const ResolvedClassForm> nativeForms() const && = delete;
    std::vector<ClassFormRef> registeredForms() const;
    const CombatRules &combatRules() const &;
    const CombatRules &combatRules() const && = delete;

 private:
    std::array<ResolvedClassForm, kClassCount> _native;
    std::map<std::string, ResolvedClassForm, std::less<>> _registered;
    CombatRules _combat;
};

/** Class restriction only: unrestricted native items return true; ordinary skill/slot/appearance checks still apply. */
bool classFormAllowsArtifact(const ResolvedClassForm &form, int nativeItem);

} // namespace mm8
