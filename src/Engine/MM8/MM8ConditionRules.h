#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm8 {
// GOG493735 dispatch and49344B..49364D. Standard enchants and spell charges are separate consumers.
bool artifactProtectsCondition(ItemId item, Condition condition);
bool isPoisonCondition(Condition condition);
} // namespace mm8
