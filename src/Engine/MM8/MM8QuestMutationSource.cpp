#include "MM8QuestMutationSource.h"

#include <algorithm>

#include "Engine/Objects/Inventory.h"
#include "Engine/Objects/Item.h"

namespace mm8 {

bool sameQuestItemSource(const Item &left, const Item &right) noexcept {
    if (left.itemId != right.itemId || left.potionPower != right.potionPower || left.goldAmount != right.goldAmount ||
        left.standardEnchantment != right.standardEnchantment ||
        left.standardEnchantmentStrength != right.standardEnchantmentStrength ||
        left.specialEnchantment != right.specialEnchantment || left.numCharges != right.numCharges ||
        left.maxCharges != right.maxCharges || left.flags != right.flags ||
        left.lichJarCharacterIndex != right.lichJarCharacterIndex ||
        left.enchantmentExpirationTime.ticks() != right.enchantmentExpirationTime.ticks() ||
        left.chestRerollSource != right.chestRerollSource ||
        left.mm6RawRecord.has_value() != right.mm6RawRecord.has_value() ||
        left.mm8RawRecord.has_value() != right.mm8RawRecord.has_value())
        return false;
    if (left.mm6RawRecord && left.mm6RawRecord->bytes != right.mm6RawRecord->bytes)
        return false;
    return !left.mm8RawRecord || std::ranges::equal(left.mm8RawRecord->bytes(), right.mm8RawRecord->bytes());
}

bool sameQuestInventorySource(const CharacterInventory &left, const CharacterInventory &right) noexcept {
    if (left._gridSize != right._gridSize || left._size != right._size || left._capacity != right._capacity || left._allocationCapacity != right._allocationCapacity ||
        left._grid != right._grid)
        return false;
    for (ItemSlot slot : left._equipment.indices())
        if (left._equipment[slot] != right._equipment[slot])
            return false;
    for (size_t index = 0; index < Inventory::MAX_ITEMS; ++index) {
        const auto &a = left._records[index];
        const auto &b = right._records[index];
        if (a.zone != b.zone || a.position != b.position || a.footprint != b.footprint || a.slot != b.slot ||
            !sameQuestItemSource(a.item, b.item))
            return false;
    }
    return true;
}

} // namespace mm8
