#include "MM8ItemUse.h"

#include <array>
#include <cassert>
#include <iterator>
#include <utility>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Objects/Character.h"

namespace mm8 {

MiscItemUse miscItemUse(ItemId item) {
    switch (std::to_underlying(item)) {
    case 634: return MISC_ITEM_USE_FLUTE;
    case 653: return MISC_ITEM_USE_OGRE_EAR;
    case 655: return MISC_ITEM_USE_GREEN_APPLE;
    case 656: return MISC_ITEM_USE_HORSESHOE;
    case 657: return MISC_ITEM_USE_ENCHANTED_AMULET;
    default: return MISC_ITEM_USE_NONE;
    }
}

ReagentUse reagentUse(ItemId item) {
    switch (std::to_underlying(item)) {
    case 200: return REAGENT_USE_HEAL;
    case 205: return REAGENT_USE_MANA;
    case 210: return REAGENT_USE_POISON;
    default: return REAGENT_USE_NONE;
    }
}

SoundId fluteSound(bool fixed) {
    return static_cast<SoundId>(fixed ? 149 : 135);
}

std::optional<SpeechId> ogreEarReaction(Class classType) {
    const std::optional<int> native = nativeClass(classType);
    if (!native)
        return std::nullopt;
    const bool monstrous = (*native >= 6 && *native <= 9) || *native >= 12; // Troll, minotaur, vampire, dragon.
    return monstrous ? SPEECH_SKILL_INCREASE : SPEECH_SP_DRAINED; // MM8 reactions 14 and 41, with MM7's portraits.
}

AmuletMonth amuletMonth(int month) {
    static constexpr std::array<AmuletMonth, 12> months = {{
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_MIGHT},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_INTELLIGENCE},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_PERSONALITY},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_ENDURANCE},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_ACCURACY},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_SPEED},
        {AMULET_REWARD_ATTRIBUTE, 1, ATTRIBUTE_LUCK},
        {AMULET_REWARD_GOLD, 1000},
        {AMULET_REWARD_FOOD, 5},
        {AMULET_REWARD_SKILL_POINTS, 2},
        {AMULET_REWARD_EXPERIENCE, 2500},
        {AMULET_REWARD_RESISTANCE, 1},
    }};
    assert(month >= 0 && month < std::ssize(months));
    return months[month];
}

std::span<const AmuletResistance> amuletResistances() {
    static constexpr std::array<AmuletResistance, 6> resistances = {{
        {MAGIC_SCHOOL_FIRE, &Character::sResFireBase},
        {MAGIC_SCHOOL_AIR, &Character::sResAirBase},
        {MAGIC_SCHOOL_WATER, &Character::sResWaterBase},
        {MAGIC_SCHOOL_EARTH, &Character::sResEarthBase},
        {MAGIC_SCHOOL_MIND, &Character::sResMindBase},
        {MAGIC_SCHOOL_BODY, &Character::sResBodyBase},
    }};
    return resistances;
}

std::optional<Condition> amuletCurse(int dayOfMonth) {
    switch (dayOfMonth) {
    case 6:
    case 20:
        return CONDITION_ERADICATED;
    case 12:
    case 26:
        return CONDITION_DEAD;
    case 4:
    case 25:
        return CONDITION_PETRIFIED;
    default:
        return std::nullopt;
    }
}

} // namespace mm8
