#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Size.h"

namespace minotaur {

// One fixed transform for both campaigns and every equipped layer; never resize the body on equipment changes.
inline constexpr std::string_view fittedIconPrefix = "minotaur-fitted/";
Sizei fittedPaperdollSize(Sizei size);
Pointi fittedPaperdollPoint(Pointi point);

/** A borrowed MM8 display model. Never applied to the source item's rules or saved identity. */
struct MinotaurItemArt {
    ItemId nativeItemId = ITEM_NULL;
    ItemType type = ITEM_TYPE_INVALID;
    Skill skill = SKILL_INVALID;
    std::string iconName;
    Pointi paperdollAnchorOffset;
    bool unique = false;
    bool nativeArtifact = false;
    int paletteVariant = 0;
    std::string bodyImage;
    int fittedIndex = -1;
    Pointi bodyOffset;
    std::string backImage;
    std::string collarImage;
    std::string collarExtraImage;
    Pointi collarOffset;
};

/** Resolves a title-native equipped item to its compatible MM8 model, if that family exists. */
std::optional<MinotaurItemArt> itemArt(GameTitle title, ItemId sourceItem);
/** Invalidates borrowed metadata when a resource installation is reopened. */
void resetItemArt();

} // namespace minotaur
