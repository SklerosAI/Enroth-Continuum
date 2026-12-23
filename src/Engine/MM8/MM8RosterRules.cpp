#include "MM8RosterRules.h"

#include <utility>
#include <vector>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"

namespace mm8 {

static constexpr int kFirstSchoolSkill = 12;
static constexpr int kSpellsPerSchool = 11;

std::vector<int> rosterSpells(const RosterCharacter &character) {
    std::vector<int> result;
    for (int school = 0; school < kSpellSchoolCount; school++)
        for (int i = 0; i < character.spellCounts[school]; i++)
            result.push_back(kSpellsPerSchool * school + i + 1);
    return result;
}

std::optional<int> rosterSpellbookSchool(const RosterCharacter &character) {
    for (int school = 0; school < kSpellSchoolCount; school++)
        if (character.skills[*engineSkill(kFirstSchoolSkill + school)])
            return school;
    return std::nullopt;
}

bool canWearByAppearance(int face, ItemType type) {
    const bool minotaurFace = face == 20 || face == 21;
    const bool dragonFace = face == 24 || face == 25;
    if (minotaurFace && (type == ITEM_TYPE_HELMET || type == ITEM_TYPE_BOOTS))
        return false;
    if (dragonFace && (type <= ITEM_TYPE_BOOTS || type == ITEM_TYPE_WAND))
        return false;
    return true;
}

bool isPlateArmorOnTrollBody(int face, ItemType type, Skill skill) {
    return (face == 22 || face == 23) && type == ITEM_TYPE_ARMOUR && skill == SKILL_PLATE;
}

bool canWear(int face, Class classType, ItemType type, int nativeItem) {
    if (!canWearByAppearance(face, type))
        return false;
    const int family = *nativeClass(classType) / 2;
    switch (nativeItem) {
    case 504: return family == 4; // Minotaur.
    case 508: return family == 6; // Vampire.
    case 514:
    case 532: return family == 5; // Dark Elf.
    case 515: return family == 2; // Knight.
    case 516: return family == 1; // Cleric.
    case 521: return classType == CLASS_MM8_LICH;
    case 529: return family == 0; // Necromancer.
    default: return true;
    }
}

std::optional<ItemSlot> equipSlot(ItemType type) {
    switch (type) {
    case ITEM_TYPE_SINGLE_HANDED:
    case ITEM_TYPE_TWO_HANDED:
    case ITEM_TYPE_WAND: return ITEM_SLOT_MAIN_HAND;
    case ITEM_TYPE_BOW: return ITEM_SLOT_BOW;
    case ITEM_TYPE_ARMOUR: return ITEM_SLOT_ARMOUR;
    case ITEM_TYPE_SHIELD: return ITEM_SLOT_OFF_HAND;
    case ITEM_TYPE_HELMET: return ITEM_SLOT_HELMET;
    case ITEM_TYPE_BELT: return ITEM_SLOT_BELT;
    case ITEM_TYPE_CLOAK: return ITEM_SLOT_CLOAK;
    case ITEM_TYPE_GAUNTLETS: return ITEM_SLOT_GAUNTLETS;
    case ITEM_TYPE_BOOTS: return ITEM_SLOT_BOOTS;
    case ITEM_TYPE_RING: return ITEM_SLOT_RING1;
    case ITEM_TYPE_AMULET: return ITEM_SLOT_AMULET;
    default: return std::nullopt;
    }
}

} // namespace mm8
