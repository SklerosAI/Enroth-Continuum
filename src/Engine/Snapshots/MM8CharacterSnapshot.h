#pragma once

class Character;
class MM8CharacterRecord;

/**
 * Applies the audited native identity, progression and learned-state field group to a detached runtime character.
 * Unsupported native values refuse before dst changes. Fields outside this group retain dst's staged values.
 *
 * This is not a complete native Character reconstruction. Conditions, resistances, awards, inventory,
 * buffs, voice/portrait state, recovery, event bits and beacons still need separate audited adapters before any
 * session can be admitted. Hidden Club/Misc skills remain the runtime's derived novice defaults.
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
