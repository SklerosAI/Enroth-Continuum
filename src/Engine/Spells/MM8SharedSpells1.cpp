#include "Engine/Spells/MM8SharedSpells1.h"

#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"

namespace mm8 {

std::optional<int> sharedSpellDamage(SpellId spell, int spellLevel, Mastery mastery, int targetHp) {
    switch (spell) {
    case SPELL_FIRE_FIRE_SPIKE:
        return grng->randomDice(spellLevel, mastery == MASTERY_GRANDMASTER ? 10 : 8);
    case SPELL_FIRE_INFERNO:
        return 12 + 2 * spellLevel;
    case SPELL_EARTH_DEATH_BLOSSOM:
        return 20 + 2 * spellLevel;
    case SPELL_EARTH_MASS_DISTORTION:
        return (pSpellDatas[spell].baseDamage + 2 * spellLevel) * targetHp / 100;
    default:
        return std::nullopt;
    }
}

bool hasteIgnoresWeakness(const Character &character) {
    return engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixHasteDeadWeakMembers.value() &&
           (character.conditions.has(CONDITION_DEAD) || character.conditions.has(CONDITION_ERADICATED));
}

} // namespace mm8
