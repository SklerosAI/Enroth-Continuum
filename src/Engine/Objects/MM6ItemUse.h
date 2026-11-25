#pragma once

#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm6 {

/**
 * Turns down a scroll, wand or hireling cast of a spell that `isVerifiedPlayerSpell` doesn't admit, with the status
 * line the spellbook shows for it and the error sound.
 *
 * @param spell                         Spell about to be cast.
 * @return                              Whether the cast was turned down.
 */
bool refuseUnadmittedSpell(SpellId spell);

/**
 * Uses the held spell scroll on a character, who casts its spell at Master with skill 5 for no spell points. The
 * cast is queued for the next frame, see `castHeldScroll`.
 *
 * @offset 0x4596E8
 * @param readerIndex                   Character whose portrait or paperdoll the scroll was used on.
 * @param isPortraitClick               Whether the scroll was used on a portrait.
 */
void useHeldScroll(int readerIndex, bool isPortraitClick);

/**
 * Casts the spell of the held scroll and uses the scroll up.
 *
 * @param scroll                        Scroll that `useHeldScroll` queued.
 * @param request                       Second message parameter that `useHeldScroll` queued.
 */
void castHeldScroll(ItemId scroll, int request);

/**
 * @offset 0x4BE0CC
 * @param wand                          MM6 wand, items 135 to 159.
 * @return                              Spell the wand casts.
 */
SpellId wandSpell(ItemId wand);

/**
 * Gives every character a hireling's Bless or Heroism: Master, power 5, two hours. It costs nothing and nobody
 * recovers from it.
 *
 * @offset 0x4A2D9C
 * @param spell                         `SPELL_BLESS` or `SPELL_HEROISM`.
 */
void castHirelingBuff(SpellId spell);

} // namespace mm6
