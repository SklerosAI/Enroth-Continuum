#pragma once

#include <array>

#include "Engine/Data/SoundEnums.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm8 {

/**
 * Writes MM8's spell costs, recoveries and damage dice into `pSpellDatas`, at the engine spell of each MM8 spell
 * number. Summon Elemental and Sacrifice, which MM8 has no number for, keep MM7's rows. Loads exactly the supplied
 * projection: optional original-provider corrections belong to decodeSpellRules, never to this later-provider loader.
 *
 * @param rules                         MM8's spell table, see `decodeSpellRules`.
 * @throws Exception                    When a damage value doesn't fit `SpellData`.
 */
void loadSpellRules(const std::array<SpellRule, kSpellRowCount> &rules);

/**
 * @return                              MM8's spell sounds and sprite objects, decoded from `MM8-Rel.exe` on first use.
 */
const SpellPresentation &spellPresentation();

/**
 * @param presentation                  MM8's spell sounds and sprite objects.
 * @param spell                         Engine spell, or the bow, blaster, unused 101 or Dragon projectile.
 * @return                              Sprite object of the spell's MM8 number.
 * @throws Exception                    For Summon Elemental and Sacrifice, which MM8 has no number for.
 */
SpriteId spriteForSpell(const SpellPresentation &presentation, SpellId spell);

/**
 * @param presentation                  MM8's spell sounds and sprite objects.
 * @param spell                         Engine spell, or the bow, blaster, unused 101 or Dragon projectile.
 * @return                              Cast sound of the spell's MM8 number. The bow, blaster and 101 projectiles
 *                                      keep MM7's sounds, and the Dragon's attack sounds like Dragon Breath.
 * @throws Exception                    For Summon Elemental and Sacrifice, which MM8 has no number for.
 */
SoundId soundForSpell(const SpellPresentation &presentation, SpellId spell);

} // namespace mm8
