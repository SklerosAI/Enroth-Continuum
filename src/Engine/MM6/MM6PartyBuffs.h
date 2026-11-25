#pragma once

#include <utility>

#include "Engine/Party.h"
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

/**
 * @offset 0x428A43
 *
 * @param party                         Party receiving the seven attribute buffs.
 * @param mastery                       Spell mastery, Normal to Master.
 * @param spellLevel                    Spell skill level.
 */
inline void applyDayOfGods(Party *party, Mastery mastery, int spellLevel) {
    const int multiplier = std::to_underlying(mastery) + 1;
    for (Character &character : party->pCharacters)
        for (CharacterBuff buff : {CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_INTELLIGENCE, CHARACTER_BUFF_PERSONALITY,
                                  CHARACTER_BUFF_ENDURANCE, CHARACTER_BUFF_ACCURACY, CHARACTER_BUFF_SPEED, CHARACTER_BUFF_LUCK})
            character.pCharacterBuffs[buff].Apply(party->GetPlayingTime() + Duration::fromHours(multiplier * spellLevel), mastery,
                                                 10 + multiplier * spellLevel, 0, -1);
}

/**
 * @offset 0x428DA4
 *
 * @param party                         Party receiving Bless, Heroism, Shield, Stone Skin and Haste.
 * @param mastery                       Spell mastery, Normal to Master.
 * @param spellLevel                    Spell skill level.
 */
inline void applyHourOfPower(Party *party, Mastery mastery, int spellLevel) {
    const int durationLevel = spellLevel * (mastery == MASTERY_MASTER ? 12 : std::to_underlying(mastery) + 1);
    const Time now = party->GetPlayingTime();
    const Time expiry = now + Duration::fromMinutes(64 + 5 * durationLevel);
    for (Character &character : party->pCharacters) {
        for (CharacterBuff buff : {CHARACTER_BUFF_BLESS, CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_STONESKIN})
            character.pCharacterBuffs[buff].Apply(expiry, mastery, 5 + spellLevel, 0, -1);
        character.pCharacterBuffs[CHARACTER_BUFF_SHIELD].Apply(expiry, mastery, 0, 0, -1);
        if (!character.IsWeak())
            character.pCharacterBuffs[CHARACTER_BUFF_HASTE].Apply(now + Duration::fromMinutes(64 + durationLevel), mastery, 0, 0, -1);
    }
}

/**
 * @offset 0x4295FE
 * @param party                         Party receiving the five protections, Wizard Eye and Feather Fall.
 * @param mastery                       Spell mastery, Normal to Master.
 * @param spellLevel                    Spell skill level.
 */
inline void applyDayOfProtection(Party *party, Mastery mastery, int spellLevel) {
    for (PartyBuff buff : {PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_BODY,
                          PARTY_BUFF_PROTECTION_FROM_MAGIC, PARTY_BUFF_WIZARD_EYE, PARTY_BUFF_FEATHER_FALL})
        party->pPartyBuffs[buff].Apply(party->GetPlayingTime() + Duration::fromHours(spellLevel + 4), mastery,
                                     (std::to_underlying(mastery) + 1) * spellLevel, 0, -1);
}

} // namespace mm6
