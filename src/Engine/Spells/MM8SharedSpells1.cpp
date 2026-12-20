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

static constexpr ItemId kLastEnchantableItem = static_cast<ItemId>(151); // The last armor or jewel of items.txt, wands follow.

static Attribute pickStandardEnchantment(ItemType type) {
    const int roll = grng->random(pItemTable->standardEnchantmentChanceSumByItemType[type]);
    int sum = 0;
    for (Attribute attribute : allEnchantableAttributes()) {
        sum += pItemTable->standardEnchantments[attribute].chanceByItemType[type];
        if (sum >= roll) // 0x429803, a roll of 0 takes the first bonus even when it can't go on the item.
            return attribute;
    }
    throw Exception("No standard enchantment for item type {}", std::to_underlying(type));
}

static ItemEnchantment pickSpecialEnchantment(ItemType type) {
    std::vector<ItemEnchantment> candidates;
    int total = 0;
    for (ItemEnchantment enchantment : pItemTable->specialEnchantments.indices()) {
        const SpecialEnchantmentData &data = pItemTable->specialEnchantments[enchantment];
        if (data.enchantmentLevel > 1)
            continue;
        total += data.chanceByItemType[type];
        if (data.chanceByItemType[type])
            candidates.push_back(enchantment);
    }
    if (candidates.empty())
        throw Exception("No special enchantment for item type {}", std::to_underlying(type));

    const int roll = grng->random(total) + 1;
    int sum = 0;
    for (ItemEnchantment enchantment : candidates) {
        sum += pItemTable->specialEnchantments[enchantment].chanceByItemType[type];
        if (sum >= roll)
            return enchantment;
    }
    return candidates.back();
}

ItemEnchantment rollWeaponEnchantment(ItemType type) {
    return isWeapon(type) ? pickSpecialEnchantment(type) : ITEM_ENCHANTMENT_NULL;
}

static void addStandardEnchantment(Item &item, ItemTreasureLevel strengthLevel) {
    item.standardEnchantment = pickStandardEnchantment(item.type());
    const Segment<int> range = pItemTable->standardEnchantmentRangeByTreasureLevel[strengthLevel];
    item.standardEnchantmentStrength = grng->random(range.back() - range.front() + 1) + range.front();
}

std::optional<int> sharedSpellDamage(SpellId spell, int spellLevel, Mastery mastery, int targetHp) {
    switch (spell) {
    case SPELL_FIRE_FIRE_SPIKE:
        return grng->randomDice(spellLevel, mastery == MASTERY_GRANDMASTER ? 10 : 8);
    case SPELL_FIRE_INFERNO:
        return 12 + 2 * spellLevel;
    case SPELL_EARTH_DEATH_BLOSSOM:
        return 20 + 2 * spellLevel;
    case SPELL_EARTH_MASS_DISTORTION:
        return (pSpellDatas[spell].baseDamage + 2 * spellLevel) * targetHp / 100;
    case SPELL_SPIRIT_SPIRIT_LASH:
        return 10 + spellLevel * grng->randomDice(2, 4); // Native43969B multiplies one two-die roll, not one roll per skill point.
    default:
        return std::nullopt;
    }
}

bool hasteIgnoresWeakness(const Character &character) {
    return engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixHasteDeadWeakMembers.value() &&
           (character.conditions.has(CONDITION_DEAD) || character.conditions.has(CONDITION_ERADICATED));
}

EnchantResult enchantItem(Item &item, Mastery mastery, int spellLevel) {
    const ItemType type = item.type();
    const bool rejectsWeapons = mastery <= MASTERY_EXPERT;
    if (item.itemId > kLastEnchantableItem || item.specialEnchantment != ITEM_ENCHANTMENT_NULL || item.standardEnchantment ||
        item.standardEnchantmentStrength || item.IsBroken() || (rejectsWeapons && isWeapon(type)))
        return ENCHANT_FAILED;

    const bool lowValue = item.GetValue() < (isWeapon(type) ? 250 : 450);
    const bool failed = grng->random(100) >= 10 * spellLevel || lowValue;
    if (mastery == MASTERY_EXPERT) {
        if (failed || type > ITEM_TYPE_LAST_NORMAL_ENCHANTABLE)
            return ENCHANT_REFUSED;
    } else {
        if (failed) {
            if (!(item.flags & ITEM_HARDENED))
                item.SetBroken();
            return lowValue ? ENCHANT_FAILED_LOW_VALUE : ENCHANT_FAILED;
        }
        if (type > ITEM_TYPE_LAST_SPECIAL_ENCHANTABLE)
            return ENCHANT_FAILED;
    }

    switch (mastery) {
    case MASTERY_NOVICE:
        addStandardEnchantment(item, ITEM_TREASURE_LEVEL_3);
        break;
    case MASTERY_EXPERT:
        if (grng->random(100) < 80)
            addStandardEnchantment(item, ITEM_TREASURE_LEVEL_4);
        else
            item.specialEnchantment = pickSpecialEnchantment(type);
        break;
    case MASTERY_MASTER:
    case MASTERY_GRANDMASTER:
        if (grng->random(100) < 80 && !isWeapon(type))
            addStandardEnchantment(item, mastery == MASTERY_GRANDMASTER ? ITEM_TREASURE_LEVEL_5 : ITEM_TREASURE_LEVEL_4);
        else
            item.specialEnchantment = pickSpecialEnchantment(type);
        break;
    default:
        throw Exception("Enchant Item cast with mastery {}", std::to_underlying(mastery));
    }
    item.flags |= ITEM_AURA_EFFECT_BLUE;
    return ENCHANT_SUCCEEDED;
}

} // namespace mm8
