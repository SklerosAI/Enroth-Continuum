#pragma once

#include "Engine/Objects/ItemEnums.h"
#include "Engine/Tables/MM6PotionCombinations.h"

namespace mm6 {

enum class ConsumableKind {
    Other,
    Herb,
    EmptyBottle,
    FilledBottle,
    UnsupportedBottle,
    InvalidTemplate,
};

// These boundaries are from the retained MM6 items.txt rows. The repeated
// bottle templates after the useitems.txt axis have no established use rule.
inline ConsumableKind classifyConsumable(ItemId id, ItemType type) {
    int value = static_cast<int>(id);
    if (value >= 160 && value <= 162)
        return type == ITEM_TYPE_REAGENT ? ConsumableKind::Herb : ConsumableKind::InvalidTemplate;
    if (value == 163)
        return type == ITEM_TYPE_POTION ? ConsumableKind::EmptyBottle : ConsumableKind::InvalidTemplate;
    if (value >= 164 && value <= 188)
        return type == ITEM_TYPE_POTION ? ConsumableKind::FilledBottle : ConsumableKind::InvalidTemplate;
    if (value >= 189 && value <= 196)
        return type == ITEM_TYPE_POTION ? ConsumableKind::UnsupportedBottle : ConsumableKind::InvalidTemplate;
    if (type == ITEM_TYPE_REAGENT || type == ITEM_TYPE_POTION)
        return ConsumableKind::InvalidTemplate;
    return ConsumableKind::Other;
}

inline bool shouldBlockDirectUse(ItemId id, ItemType type) {
    return classifyConsumable(id, type) != ConsumableKind::Other;
}

inline bool shouldBlockItemOnItemUse(ItemId id, ItemType type) {
    // MM6 spell scrolls occupy the numeric range used by MM7 reagents and
    // potions. The inherited item-on-item dispatch checks raw IDs.
    return shouldBlockDirectUse(id, type) ||
           (id >= ITEM_FIRST_REAGENT && id <= ITEM_LAST_POTION);
}

/** What comes of right-clicking an item in the backpack with an MM6 herb or bottle in hand. */
struct PotionMix {
    enum class Kind {
        ShowInfo, // Nothing mixes, the clicked item's description shows.
        Product, // The clicked item turns into `product`.
        Explosion, // Both items are lost and the mix blows up at `explosionLevel`.
    };
    Kind kind = Kind::ShowInfo;
    ItemId product = ITEM_NULL;
    int explosionLevel = 0;
    bool emptyBottle = false; // Whether the character gets an empty bottle back.
};

/**
 * @offset 0x410B16
 *
 * @param held                          Item in hand, a herb or a bottle.
 * @param target                        Item clicked in the backpack, a herb or a bottle.
 * @param combinations                  The useitems.txt mixing table.
 * @return                              What the mix gives. Bottles 189 to 196 count as the empty bottle 163, and an
 *                                      empty bottle in hand only shows the clicked item.
 */
inline PotionMix mixPotions(ItemId held, ItemId target, const PotionCombinations &combinations) {
    auto normalized = [](ItemId id) {
        return id >= static_cast<ItemId>(189) && id <= static_cast<ItemId>(196) ? static_cast<ItemId>(163) : id;
    };
    held = normalized(held);
    target = normalized(target);
    auto mixable = [](ItemId id) {
        return id >= static_cast<ItemId>(PotionCombinations::FIRST_ID) && id <= static_cast<ItemId>(PotionCombinations::LAST_ID);
    };
    if (held == static_cast<ItemId>(163) || !mixable(held) || !mixable(target))
        return {};

    const PotionCombinationOutcome outcome = combinations.lookup(held, target);
    if (outcome.kind == PotionCombinationKind::Product) {
        PotionMix result{PotionMix::Kind::Product, outcome.product};
        result.emptyBottle = held > static_cast<ItemId>(163) && target > static_cast<ItemId>(163);
        return result;
    }
    if (outcome.marker[0] == 'E' && outcome.marker[1] >= '1' && outcome.marker[1] <= '4')
        return {PotionMix::Kind::Explosion, ITEM_NULL, outcome.marker[1] - '0'};
    return {};
}

} // namespace mm6
