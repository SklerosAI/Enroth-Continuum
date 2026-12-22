#pragma once

#include "MM8ExtendedRoster.h"

struct Party;
class MM8SaveEnvelope;
namespace mm8 { class CustomRecruitCatalog; }

/** Checks complete saved bindings against copied definitions/instances and projects every body before admission. */
void validateMM8ExtendedSessionRoster(const MM8ExtendedRoster &state, const mm8::CustomRecruitCatalog &catalog,
                                      const MM8ExtendedCharacterContext &context);

/**
 * Moves every saved binding whose current definition lists the saved version as compatible to the current version,
 * in both the additional-body and fork owners. Saved bodies are kept as they are. Bindings the current definitions
 * don't accept stay unchanged, so validation refuses them.
 *
 * @param catalog                       Current recruit definitions.
 * @param state                         Decoded additional-body owner of `packet`, updated in place.
 * @param packet                        Session packet whose `ec8chars.bin` and `ec8fork.bin` are rewritten.
 */
void migrateMM8ExtendedSessionDefinitions(const mm8::CustomRecruitCatalog &catalog, MM8ExtendedRoster *state, MM8SaveEnvelope *packet);

/**
 * Complete additional owner over immutable catalog templates. The caller must first verify the ORIGINAL Party's
 * fresh reset receipt. Never use this factory path for imported state or as a missing retained-body fallback.
 * Copies/prepares all current beacon coordinates, captures current receipt/order/reference owners, and leaves source intact.
 */
MM8ExtendedRoster captureMM8FreshAdditionalCharacters(const Party &source, const mm8::CustomRecruitCatalog &catalog,
                                                     const MM8ExtendedCharacterContext &context);
/** Requires every original body/binding, preserving its opaque backing and never replaying a definition template. */
MM8ExtendedRoster captureMM8RetainedAdditionalCharacters(const Party &source, const MM8ExtendedRoster &original,
                                                        const mm8::CustomRecruitCatalog &catalog,
                                                        const MM8ExtendedCharacterContext &context);

/**
 * Adds bodies to the staged native fifty, validates native-shadow order and provenance placeholders, then restores
 * full occupied IDs/caster references in one detached Party transaction. Definition insertion order is irrelevant.
 * Fee-settlement receipts remain independent of membership, allowing explicit custom starting/scripted parties.
 * No callbacks, reset, overlays, RNG, global publication or second persistent mutable body bank.
 */
void applyMM8AdditionalCharacters(const MM8ExtendedRoster &state, const mm8::CustomRecruitCatalog &catalog,
                                 const MM8ExtendedCharacterContext &context, Party *party);
