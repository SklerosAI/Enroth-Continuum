#pragma once

#include "Engine/Data/ObjectEnums.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/SpellEnums.h"

#include "Library/Color/Color.h"
#include "Library/Geometry/Vec.h"

namespace mm6 {

/**
 * Plays a one-shot sparkle from `doverlay.bin` over a character's portrait.
 *
 * @offset 0x4358F0
 * @param overlayId                     Overlay id in `doverlay.bin`, 5010 is the Bless sparkle.
 * @param characterIndex                0-based index of the character.
 */
void sparklePortrait(int overlayId, int characterIndex);

/**
 * Plays the sparkle of a buff potion over the portrait of the character who drank it. Other potions have none.
 *
 * @offset 0x459300
 * @param potion                        Potion drunk.
 * @param characterIndex                0-based index of the character.
 */
void sparklePotionPortrait(ItemId potion, int characterIndex);

/**
 * Plays the portrait sparkles of a player spell that took effect, on the characters MM6.exe's cast routine sparkles
 * for that spell. A spell with no sparkle does nothing.
 *
 * @offset 0x422BE0
 * @param spell                         MM6 spell.
 * @param mastery                       Caster's mastery.
 * @param targetCharacterIndex          Character the spell was cast on, for the spells that take one.
 */
void sparkleSpellPortraits(SpellId spell, Mastery mastery, int targetCharacterIndex);

/**
 * Draws the screen overlays over the HUD: the portrait sparkles, the Bless, Heroism, Haste, Shield and Stone Skin
 * icons on each portrait, the Fly, Water Walk and Guardian Angel icons in the corners of the 3D view, and the splashes
 * over hit monsters. Then advances the overlay list by one frame.
 *
 * @offset 0x4361A0
 */
void drawScreenOverlays();

/**
 * Leaves a dot of an object's trail colour where the object flies, as MM6's particle system does for an object with
 * the trail flag. The dot drifts up and lasts 256 to 319 ticks. MM6's fire and line trails offset their dot along the
 * object's path, the port leaves all three at the object.
 *
 * @offset 0x4348E0
 * @param pos                           Object's position.
 * @param flags                         Object's flags, nothing is left without `OBJECT_DESC_TRAIL_PARTICLE`.
 * @param color                         Object's trail colour.
 */
void createTrailDot(Vec3f pos, ObjectDescFlags flags, Color color);

} // namespace mm6
