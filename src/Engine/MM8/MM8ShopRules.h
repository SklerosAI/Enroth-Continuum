#pragma once

#include <optional>

#include "Engine/Data/HouseEnums.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/NPCEnums.h"

namespace mm8 {

struct ShopItemView {
    int number = 0;
    ItemType type = ITEM_TYPE_INVALID;
    Skill skill = SKILL_MISC; // Definition skill before the Club combat preference.
    int baseValue = 0;
    bool stolen = false;
};

/** Native merchant refusal, before pricing. GrayFace removes the special-artifact limit and rejects zero-value sales. */
inline std::optional<MerchantPhrase> shopItemRefusal(const ShopItemView &item, HouseType shop, bool fixArtifacts, bool selling) {
    const bool recipe = shop == HOUSE_TYPE_ALCHEMY_SHOP && item.number >= 700 && item.number <= 731;
    if (item.number <= 0 || (!recipe && (item.number >= 600 || (!fixArtifacts && item.number >= 538))))
        return MERCHANT_PHRASE_INVALID_ACTION;
    bool compatible = false;
    switch (shop) {
    case HOUSE_TYPE_WEAPON_SHOP:
        compatible = isWeapon(item.type);
        break;
    case HOUSE_TYPE_ARMOR_SHOP:
        compatible = isArmor(item.type);
        break;
    case HOUSE_TYPE_MAGIC_SHOP:
        compatible = item.skill == SKILL_MISC || item.skill == SKILL_CLUB || item.type == ITEM_TYPE_BOOK;
        break;
    case HOUSE_TYPE_ALCHEMY_SHOP:
        compatible = item.type == ITEM_TYPE_REAGENT || item.type == ITEM_TYPE_POTION || item.type == ITEM_TYPE_MESSAGE_SCROLL;
        break;
    default:
        break;
    }
    if (!compatible)
        return MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
    if (fixArtifacts && selling && item.baseValue == 0)
        return MERCHANT_PHRASE_INVALID_ACTION;
    if (item.stolen)
        return MERCAHNT_PHRASE_STOLEN_ITEM;
    return std::nullopt;
}

/** Original transaction acceptance. The selected GOG handler retains its separate legacy message-scroll range. */
inline bool shopAcceptsItem(const ShopItemView &item, HouseType shop, bool fixArtifacts) {
    if (shopItemRefusal(item, shop, fixArtifacts, false))
        return false;
    return shop != HOUSE_TYPE_ALCHEMY_SHOP || item.type != ITEM_TYPE_MESSAGE_SCROLL || (item.number >= 740 && item.number <= 771);
}

} // namespace mm8
