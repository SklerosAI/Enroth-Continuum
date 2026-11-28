#pragma once

#include "Engine/GameTitle.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Objects/ItemEnums.h"

namespace minotaur {

/** The owner's trilogy rule: Minotaurs may wear body armor, but never helmets, boots or shields. */
inline bool equipmentAllowed(GameTitle title, Class cls, int face, ItemType type, int previousFace = -1) {
    const bool minotaur = title == GameTitle::MM6 ? isMM6Class(cls) || (face >= 12 && face <= 13) :
        title == GameTitle::MM7 && (isMM7Face(face) || (face == 23 || face == 24) && isMM7Face(previousFace));
    return !minotaur || (type != ITEM_TYPE_HELMET && type != ITEM_TYPE_BOOTS && type != ITEM_TYPE_SHIELD);
}

} // namespace minotaur
