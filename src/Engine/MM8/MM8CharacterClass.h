#pragma once

#include <memory>
#include <span>
#include <string>

#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Resistance.h"

class Character;

namespace mm8 {

/** Checked native shadow and optional form grammar/version, copied by value without resolving a provider. Queue/save this value, never a rule pointer. */
ClassFormIdentity characterClassIdentity(const Character &character);

/** Borrow a resident definition until the supplied catalog is replaced/destroyed; no native-shadow fallback. */
const ResolvedClassForm &characterClassForm(const Character &character, const ClassFormCatalog &catalog);
const ResolvedClassForm &characterClassForm(const Character &character, const ClassFormCatalog &&catalog) = delete;

/** Requires the live MM8 engine's owned selected catalog. Missing resources and foreign titles refuse. */
const ResolvedClassForm &characterClassForm(const Character &character);

/** Native/stat-priority condition and its single selected percentage, independent of portrait priority settings. */
Condition characterStatCondition(const Character &character);
int characterConditionStatPercent(const Character &character, Attribute stat);
/** Native age/condition truncation of the stored stat, before item, magic and permanent bonus banks. */
int characterStatAfterAgeAndCondition(const Character &character, Attribute stat);

/** Native skill index0..38. Rank caps come from the resolved form, not the numeric shadow or global defaults. */
int characterSkillRankCap(const Character &character, int nativeSkill, const ClassFormCatalog &catalog);
int characterSkillRankCap(const Character &character, int nativeSkill);

/**
 * Same seven native base-storage member pointers, with the resolved form's getter additions/sentinel policy.
 * immune names the65000 getter sentinel only; incoming-damage negation remains the separate form highResistance policy.
 */
ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute, const ClassFormCatalog &catalog);
ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute);

/** Pure checked identity change. It owns no catalog/rule/body pointers and never changes character defaults. */
struct ClassFormTransitionPlan {
    ClassFormIdentity source;
    ClassFormIdentity target;
    ClassPromotionVitalsPolicy vitals = ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT;
};

/** Explicit creation reset only. Preserves appearance/name and unrelated fields, refills creation stats/skills/vitals. */
void resetCharacterCreation(Character &character, const ClassFormIdentity &identity);

/** Requires one exact direct promotion edge, including explicit native conversion edges. No pair arithmetic. */
ClassFormTransitionPlan prepareClassFormPromotion(const ClassFormCatalog &catalog, const ClassFormIdentity &current,
                                                  const ClassFormIdentity &exactTarget);
/** Native Set/Add assignment semantics allow same-class, downgrade and cross-family destinations. Registered refs refuse. */
ClassFormTransitionPlan prepareNativeClassAssignment(const ClassFormCatalog &catalog, const ClassFormIdentity &current,
                                                     const ClassFormIdentity &exactTarget);

struct CharacterClassTransitionRequest {
    std::string instanceId;
    ClassFormIdentity expectedSource;
    ClassFormIdentity exactTarget;
};

/**
 * Delayed live class publication. Owns copied refs/bindings and opaque resource/session generations.
 * The original Party must remain the selected live Party. No Character, body or catalog pointers are retained.
 * Promotion and native Add keep nonidentity fields at commit time. Native Set additionally owns its prepared Lich
 * transformation scalars, rejecting changed sources before publication. Other fields retain their current values.
 * This does not preflight quest rewards, activate EVT bindings or admit production class manifests.
 */
class CharacterClassTransaction {
 public:
    ~CharacterClassTransaction();
    CharacterClassTransaction(CharacterClassTransaction &&) noexcept;
    CharacterClassTransaction &operator=(CharacterClassTransaction &&) noexcept;
    bool stillCurrent() const noexcept;
    /** Successful one-shot commit still matches its terminal class/scalars and all original owner fences. */
    bool committedStillCurrent() const noexcept;
    /** One attempt only. Rechecks every participant before allocation-free identity swaps, with no callbacks. */
    bool commit() noexcept;

 private:
    CharacterClassTransaction();
    enum class Operation { PROMOTION, NATIVE_ASSIGNMENT, NATIVE_SET };
    bool matchesState(bool terminal) const noexcept;
    static CharacterClassTransaction prepare(std::span<const CharacterClassTransitionRequest> requests, Operation operation);
    friend CharacterClassTransaction prepareCharacterClassPromotions(std::span<const CharacterClassTransitionRequest>);
    friend CharacterClassTransaction prepareNativeCharacterClassAssignments(std::span<const CharacterClassTransitionRequest>);
    friend CharacterClassTransaction prepareNativeCharacterClassSetAssignments(std::span<const CharacterClassTransitionRequest>);
    struct State;
    std::unique_ptr<State> _state;
};

/** Selected live MM8 Party only. Every requested source and target validates before any identity write. */
CharacterClassTransaction prepareCharacterClassPromotions(std::span<const CharacterClassTransitionRequest> requests);
CharacterClassTransaction prepareNativeCharacterClassAssignments(std::span<const CharacterClassTransitionRequest> requests);
/** Native Set only. Destination1 includes its audited stored resistance/appearance transformation. */
CharacterClassTransaction prepareNativeCharacterClassSetAssignments(std::span<const CharacterClassTransitionRequest> requests);

} // namespace mm8
