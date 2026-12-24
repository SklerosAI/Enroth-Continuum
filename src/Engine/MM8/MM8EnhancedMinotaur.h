#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <vector>

#include "Engine/MM8/MM8ClassForms.h"

class EvtProgram;

namespace mm8 {

struct PromotionQuestBindingDefinition;

enum class EnhancedMinotaurPath { MINOTAUR_PATH_LIGHT, MINOTAUR_PATH_DARK };

/** Exact versioned built-in identities. Native shadows stay8/9; native/default class identities remain distinct. */
ClassFormIdentity enhancedMinotaurClass(EnhancedMinotaurPath path, bool promoted);

/** Only these four IDs are reserved. Other authored IDs, including unrelated enroth names, stay available. */
bool isEnhancedMinotaurFormId(std::string_view id) noexcept;

/**
 * @param identity                      Class identity of a character or form.
 * @return                              Magic path of an enhanced Minotaur or Minotaur Lord form, or `std::nullopt` for
 *                                      any other class.
 */
std::optional<EnhancedMinotaurPath> enhancedMinotaurPath(const ClassFormIdentity &identity);

/**
 * Pure copied rule package. Preserves native Minotaur names, HP, stats and species policy, and uses Cleric SP inputs.
 * Starting forms add eligible skill choices rather than granting learned mastery, spells or promotion rewards.
 * Does not adopt native recruits/existing characters or intercept their authored promotion transactions.
 */
std::array<ClassFormDefinition, 4> enhancedMinotaurForms(const ClassFormNativeContext &native);

/** Exact compiled quest sites. Matching base forms promote only in their native family, otherwise retain honorary roles. */
std::vector<PromotionQuestBindingDefinition> enhancedMinotaurPromotionBindings(
    std::span<const PromotionQuestBindingDefinition> authored = {}, const EvtProgram *selectedProgram = nullptr);

} // namespace mm8
