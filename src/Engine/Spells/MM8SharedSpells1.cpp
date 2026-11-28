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

bool hasteIgnoresWeakness(const Character &character) {
    return engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixHasteDeadWeakMembers.value() &&
           (character.conditions.has(CONDITION_DEAD) || character.conditions.has(CONDITION_ERADICATED));
}

} // namespace mm8
