#include "MM8RegenerationRules.h"

#include <utility>

namespace mm8 {
EquipmentRegeneration equipmentRegeneration(ItemId item, ItemEnchantment enchantment) {
    const int id = std::to_underlying(item);
    if (id > 151)
        return {id == 509 || id == 520, id == 513};
    if (id <= 0)
        return {};
    switch (enchantment) {
    case ITEM_ENCHANTMENT_OF_REGENERATION:
    case ITEM_ENCHANTMENT_OF_LIFE:
    case ITEM_ENCHANTMENT_OF_PHOENIX:
    case ITEM_ENCHANTMENT_OF_TROLL: return {true, false};
    case ITEM_ENCHANTMENT_OF_MANA:
    case ITEM_ENCHANTMENT_OF_ECLIPSE:
    case ITEM_ENCHANTMENT_OF_UNICORN: return {false, true};
    case ITEM_ENCHANTMENT_OF_PLENTY: return {true, true};
    default: return {};
    }
}

int regenerationSkillHealing(int level, Mastery mastery) {
    return level > 0 && mastery >= MASTERY_NOVICE && mastery <= MASTERY_GRANDMASTER ? std::to_underlying(mastery) : 0;
}
} // namespace mm8
