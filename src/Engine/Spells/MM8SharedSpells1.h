#pragma once

#include <optional>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/SpellEnums.h"

class Character;
struct Item;

namespace mm8 {

/**
 * How MM8's cast queue turns down a cast of a shared spell that can't take effect where it was cast. Both show the
 * reason and play the fail sound. MM8 never sets a fraction of the recovery, as `gameplay.spell_failure_recovery_mod`
 * does for MM6 and MM7.
 */
enum class Refusal {
    REFUSAL_NO_RECOVERY, // 0x427D06.
    REFUSAL_FULL_RECOVERY, // 0x42945B, the spell's whole recovery without the cast reaction.
};
using enum Refusal;

/**
 * How a cast of Enchant Item ends in MM8.
 */
enum class EnchantResult {
    ENCHANT_SUCCEEDED, // 0x42CC3B, the item glows and the caster recovers.
    ENCHANT_REFUSED, // 0x427CEC, "Spell failed" with no recovery.
    ENCHANT_FAILED, // 0x42A002, the item's owner reacts and the caster recovers without the cast reaction.
    ENCHANT_FAILED_LOW_VALUE, // As `ENCHANT_FAILED`, with "Item is not of high enough quality".
};
using enum EnchantResult;

/**
 * @param spell                         Engine spell from MM8's shared damage consumers.
 * @param spellLevel                    Caster's level in the spell's skill.
 * @param mastery                       Caster's mastery in the spell's skill.
 * @param targetHp                      Hit points of the monster hit.
 * @return                              Damage that MM8's spell damage function 0x43962C hard-codes for the spell, or
 *                                      nothing for a spell that rolls its spell table row.
 */
std::optional<int> sharedSpellDamage(SpellId spell, int spellLevel, Mastery mastery, int targetHp);

/**
 * @param character                     Party member with the Weak condition.
 * @return                              Whether the member's weakness doesn't stop Haste. Only MM8 with
 *                                      `gameplay.fix_haste_dead_weak_members` ignores a dead or eradicated member, as
 *                                      the GrayFace patch does.
 */
bool hasteIgnoresWeakness(const Character &character);

/**
 * Casts Enchant Item on an item the way MM8 does at 0x429623. It works at every mastery, breaks the item on a failed
 * roll at Novice, Master and Grandmaster, and draws the standard bonus strength from stditems.txt's range of treasure
 * level 3 at Novice, 4 at Expert and Master and 5 at Grandmaster.
 *
 * @param item                          Item to enchant.
 * @param mastery                       Caster's Water mastery.
 * @param spellLevel                    Caster's Water level, the chance is 10% per level.
 * @return                              How the cast ends.
 */
EnchantResult enchantItem(Item &item, Mastery mastery, int spellLevel);
/** Successful weapon-enchantment rerolls use the exact native 0..1 special-enchantment pool and weighted draw. */
ItemEnchantment rollWeaponEnchantment(ItemType type);

} // namespace mm8
