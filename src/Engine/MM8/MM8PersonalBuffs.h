#pragma once

#include <cstdint>

#include "Engine/Objects/CharacterEnums.h"

#include "Core/Time/Time.h"

struct SpellBuff;
class Character;

namespace mm8 {

/**
 * Live MM8 personal Set: mastery0..4, full native power WORD, literal caster0 and unchanged flags.
 * Earlier expiry refuses unless the live MM8 stronger-shorter fix accepts a strictly stronger power; equality
 * accepts. Overlay WORDs are retained even above the physical bank;
 * replacing a prior value uses the bounded MM8 overlay-release policy. This is not a party-source resolver.
 */
bool applyPersonalBuff(SpellBuff *buff, Time expiry, Mastery mastery, uint16_t power, int overlayId = 0);

/**
 * @offset 0x491B7F
 *
 * Resets the personal buffs of a resting MM8 character. MM8-Rel.exe resets the first 20 of the 27 buff records, so
 * Personality, Speed, Resist Water, Water Walk, Glamour, Levitate and Mist Form outlast a rest.
 *
 * @param character                     Character who rests.
 */
void resetRestedBuffs(Character *character);

} // namespace mm8
