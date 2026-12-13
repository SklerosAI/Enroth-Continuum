#pragma once

#include "Engine/Objects/ItemEnums.h"
#include "Engine/Objects/CharacterEnums.h"

namespace mm8 {
struct EquipmentRegeneration {
    bool health = false;
    bool mana = false;
    friend bool operator==(const EquipmentRegeneration &, const EquipmentRegeneration &) = default;
};

// GOG493CED..493D61: native item151 cutoff, native artifact identities, no MM7 item aliases.
EquipmentRegeneration equipmentRegeneration(ItemId item, ItemEnchantment enchantment);
// GOG493E47..493E9F: mastery contributes1..4, independent of learned rank.
int regenerationSkillHealing(int level, Mastery mastery);
} // namespace mm8
