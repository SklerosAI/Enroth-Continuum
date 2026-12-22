#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8ClassForms.h"

#include "MM8ForkState.h"

class Blob;

inline constexpr std::string_view MM8_CLASS_FORM_STATE_ENTRY = "ec8forms.bin";

/** Native identity is explicit: a missing form means the exact nativeShadow, not a manifest default. */
struct MM8ClassFormBinding {
    std::string instanceId;
    int nativeShadow = 0; // Actual MM8 class number0..15, never an engine Class enum or a new custom numeric ID.
    std::optional<mm8::ClassFormRef> form;
    bool operator==(const MM8ClassFormBinding &) const = default;
};

/** When required, this owner covers every retained instance, including inactive/native characters. */
struct MM8ClassFormState {
    std::vector<MM8ClassFormBinding> characters;
    bool operator==(const MM8ClassFormState &) const = default;
};

/** Caller supplies classes from decoded native bodies; validation never reads or changes body bytes. */
struct MM8ClassFormBodyBinding {
    std::string instanceId;
    int nativeShadow = 0;
};

/** Complete dense retained identity/body domain and class definitions, all copied at construction. */
class MM8ClassFormStateContext {
 public:
    MM8ClassFormStateContext(GameTitle title, const MM8ForkContext &instances,
                            std::span<const MM8ClassFormBodyBinding> bodies, const mm8::ClassFormCatalog &catalog);
    const std::vector<MM8ForkCharacterBinding> &instances() const { return _instances; }
    const std::vector<MM8ClassFormBodyBinding> &bodies() const { return _bodies; }
    const mm8::ClassFormCatalog &catalog() const { return _catalog; }

 private:
    std::vector<MM8ForkCharacterBinding> _instances;
    std::vector<MM8ClassFormBodyBinding> _bodies;
    mm8::ClassFormCatalog _catalog;
};

/**
 * EC8L/version1/title8 owner, at most1MiB; the existing fork identity grammar/128-byte limit applies.
 * Rows are canonically ordered by instance ID. Decode checks kinds, widths, duplicates and exact EOF atomically.
 * Structural encoding alone does not prove complete coverage or resource compatibility: validate before admission.
 */
void encodeMM8ClassFormState(const MM8ClassFormState &state, GameTitle title, Blob *dst);
void decodeMM8ClassFormState(const Blob &bytes, GameTitle title, MM8ClassFormState *dst);

/** Pure structural coverage and row-to-body shadow check, before consulting any selected definition provider. */
void validateMM8ClassFormBodyBindings(const MM8ClassFormState &state, const MM8ForkContext &instances,
                                     std::span<const MM8ClassFormBodyBinding> bodies);
/**
 * Moves each saved form whose loaded form lists the saved version in `compatibleVersions` to the loaded version.
 * Rows the loaded pack doesn't accept stay as saved, for `requireMM8ClassFormResources` to refuse.
 *
 * @param catalog                       Loaded class forms.
 * @param state                         Decoded saved owner, changed in place.
 * @return                              Whether any row moved.
 */
bool migrateMM8ClassFormVersions(const mm8::ClassFormCatalog &catalog, MM8ClassFormState *state);
/** Required saved content compatibility, naming the form, versions and instance it refuses. Only called after structural body validation. */
void requireMM8ClassFormResources(const MM8ClassFormState &state, const mm8::ClassFormCatalog *catalog);

/** Checks every retained identity exactly once, both body shadows, and exact definition/version compatibility. */
void validateMM8ClassFormState(const MM8ClassFormState &state, const MM8ClassFormStateContext &context);

/**
 * Pure required-capability/owner pairing check. Whole-session admission additionally classifies resource failures.
 * Absence without the capability produces an empty result; presence without it and missing required owners refuse.
 * Required owners are fully decoded and context-validated before replacing dst. No native-only owner is synthesized.
 */
void readMM8ClassFormOwner(const Blob *bytes, bool required, GameTitle title,
                         const MM8ClassFormStateContext &context, MM8ClassFormState *dst);
