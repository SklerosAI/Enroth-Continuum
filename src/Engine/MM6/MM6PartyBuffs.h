#pragma once

#include "Engine/PartyEnums.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm6 {

inline constexpr PartyBuff guardianAngelBuff = PARTY_BUFF_HASTE; // MM6 keeps Guardian Angel in persisted party slot 8.

/**
 * @param buff                          Shared party buff slot.
 * @return                              MM6 spell whose name labels the buff, or SPELL_NONE for an unused MM6 slot.
 */
inline SpellId partyBuffSpell(PartyBuff buff) {
    switch (buff) {
        case PARTY_BUFF_TORCHLIGHT: return static_cast<SpellId>(1);
        case PARTY_BUFF_RESIST_FIRE: return static_cast<SpellId>(3);
        case PARTY_BUFF_IMMOLATION: return static_cast<SpellId>(8);
        case PARTY_BUFF_WIZARD_EYE: return static_cast<SpellId>(12);
        case PARTY_BUFF_RESIST_AIR: return static_cast<SpellId>(14);
        case PARTY_BUFF_FEATHER_FALL: return static_cast<SpellId>(16);
        case PARTY_BUFF_SHIELD: return static_cast<SpellId>(17);
        case PARTY_BUFF_FLY: return static_cast<SpellId>(21);
        case PARTY_BUFF_RESIST_WATER: return static_cast<SpellId>(25);
        case PARTY_BUFF_WATER_WALK: return static_cast<SpellId>(27);
        case PARTY_BUFF_PROTECTION_FROM_MAGIC: return static_cast<SpellId>(36);
        case PARTY_BUFF_STONE_SKIN: return static_cast<SpellId>(38);
        case guardianAngelBuff: return static_cast<SpellId>(50);
        case PARTY_BUFF_HEROISM: return static_cast<SpellId>(51);
        case PARTY_BUFF_RESIST_BODY: return static_cast<SpellId>(69);
        case PARTY_BUFF_DAY_OF_GODS: return static_cast<SpellId>(83);
        default: return SPELL_NONE;
    }
}

} // namespace mm6
