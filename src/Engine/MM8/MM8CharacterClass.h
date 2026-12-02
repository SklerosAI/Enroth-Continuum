#pragma once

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

/** Native skill index0..38. Rank caps come from the resolved form, not the numeric shadow or global defaults. */
int characterSkillRankCap(const Character &character, int nativeSkill, const ClassFormCatalog &catalog);
int characterSkillRankCap(const Character &character, int nativeSkill);

/**
 * Same seven native base-storage member pointers, with the resolved form's getter additions/sentinel policy.
 * immune names the65000 getter sentinel only; incoming-damage negation remains the separate form highResistance policy.
 */
ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute, const ClassFormCatalog &catalog);
ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute);

} // namespace mm8
