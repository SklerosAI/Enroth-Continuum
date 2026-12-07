#pragma once

#include <cstdlib>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/ItemEnums.h"

namespace horseshoe {

inline ItemId itemForTitle(GameTitle title) {
    return title == GameTitle::MM6 ? static_cast<ItemId>(463) : ITEM_HORSESHOE;
}

inline bool skillPointChoiceEnabled(GameTitle title, const char *flag) {
    return (title == GameTitle::MM6 || title == GameTitle::MM7) && (!flag || std::string_view(flag) == "1");
}

inline bool skillPointChoiceEnabled(GameTitle title) {
    const char *flag = title == GameTitle::MM6 ? std::getenv("ENROTH_MM6_HORSESHOE_SKILL_POINTS") :
                                              std::getenv("ENROTH_MM7_HORSESHOE_SKILL_POINTS");
    return skillPointChoiceEnabled(title, flag);
}

} // namespace horseshoe
