#pragma once

class Character;
class MM8CharacterRecord;
namespace mm8 { struct PortraitRules; }

/**
 * Applies the audited native identity, progression and learned-state field group to a detached runtime character.
 * Unsupported native values refuse before dst changes. Fields outside this group retain dst's staged values.
 *
 * This field group alone does not reconstruct a complete native Character. Inventory and flags have their own adapters.
 * Resistances, native buffs, portrait expressions/animations and beacons still need complete session ownership.
 * Hidden Club/Misc skills remain the runtime's derived novice defaults.
 */
void applyMM8CharacterProgression(const MM8CharacterRecord &src, Character *dst);

/**
 * Captures the same field group into a copy of original native backing. No zero-filled native record is created,
 * and every unowned byte, including extra items, award/resistance backing and text tails, remains untouched.
 * Unsupported learned state or numeric narrowing refuses before dst changes. No save admission is provided.
 */
void captureMM8CharacterProgression(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst);

/** Applies only the audited seven attribute pairs, armor class, age bonus and birth year to a detached copy. */
void applyMM8CharacterAttributes(const MM8CharacterRecord &src, Character *dst);

/** Captures only that attribute/age group into original backing, with checked signed native widths. */
void captureMM8CharacterAttributes(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst);

/** Applies 18 mapped conditions. Native slots 18/19 must be zero, and negative timestamps refuse. */
void applyMM8CharacterConditions(const MM8CharacterRecord &src, Character *dst);
void captureMM8CharacterConditions(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst);

/** Applies current/previous face and voice with explicit MM8 rules. Sex follows native default face dispatch. */
void applyMM8CharacterAppearance(const MM8CharacterRecord &src, const mm8::PortraitRules &rules, Character *dst);

/** Refuses unsupported portraits/voices or a runtime sex inconsistent with the native derived value. */
void captureMM8CharacterAppearance(const Character &src, const MM8CharacterRecord &backing,
                                  const mm8::PortraitRules &rules, MM8CharacterRecord *dst);

/** Native ordinary and turn-based consumers use an unsigned16 tick count. Runtime capture checks that range. */
void applyMM8CharacterRecovery(const MM8CharacterRecord &src, Character *dst);
void captureMM8CharacterRecovery(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst);

/** Copies both complete512-bit native numeric groups directly, without giveAward, script, sound or animation effects. */
void applyMM8CharacterFlags(const MM8CharacterRecord &src, Character *dst);
void captureMM8CharacterFlags(const Character &src, const MM8CharacterRecord &backing, MM8CharacterRecord *dst);
